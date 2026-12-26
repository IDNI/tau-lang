#
# The two limits of a command, time-limit (seconds) and memory-limit (MB):
# a command that reaches one answers that limit, never a verdict and never
# UNKNOWN, and the session answers the next command as before. The control
# commands (get, set, help, ...) are exempt. A run is bounded step by step.
#

include(add_repl_test)

# The factors of the prime 2^127 - 1 below 2^64: no solver refutes their
# existence in a reasonable time (a minute and more), and its search grows
# by megabytes a second. Over values, closed, and over output streams.
set(_prime "{170141183460469231731687303715884105727}:bv[128]")
set(_half "{18446744073709551616}:bv[128]")
set(_values "x:bv[128] * y:bv[128] = ${_prime} && x:bv[128] > {1}:bv[128] && y:bv[128] > {1}:bv[128] && x:bv[128] < ${_half} && y:bv[128] < ${_half}")
set(_closed "ex x:bv[128] ex y:bv[128] (${_values})")
set(_streams "o1[t]:bv[128] * o2[t]:bv[128] = ${_prime} && o1[t]:bv[128] > {1}:bv[128] && o2[t]:bv[128] > {1}:bv[128] && o1[t]:bv[128] < ${_half} && o2[t]:bv[128] < ${_half}")

# The same question as the goal of an until, decided through synthesis.
set(_slow_until "(o3[t]:bv[128] != i1[t]:bv[128]) until (${_streams})")

# Each command family, under each limit: the answer names the limit, and is
# never a verdict, an assignment, a step or UNKNOWN.
set(_cases
	"sat|sat ex x, y (${_values})"
	"normalize|n ${_closed}"
	"solve|solve ${_values}"
	"realizable|realizable always (${_streams})"
	"unrealizable|unrealizable always (${_streams})"
	"run|run 1 steps always (${_streams}).")
foreach(_case IN LISTS _cases)
	string(FIND "${_case}" "|" _bar)
	string(SUBSTRING "${_case}" 0 ${_bar} _name)
	math(EXPR _bar "${_bar} + 1")
	string(SUBSTRING "${_case}" ${_bar} -1 _cmd)
	add_repl_test(global_limits-time_${_name}
		"${_cmd}" "time limit reached .time-limit, 2 s." NO_TRACE
		FAIL_REGEX "%[0-9]+: |:= |no solution|UNKNOWN" TIMEOUT 60
		FLAGS --time-limit 2 REQUIRES bv)
	add_repl_test(global_limits-memory_${_name}
		"${_cmd}" "memory limit reached" NO_TRACE
		FAIL_REGEX "%[0-9]+: |:= |no solution|UNKNOWN" TIMEOUT 60
		FLAGS --memory-limit 16 --time-limit 30 REQUIRES bv)
endforeach()
add_repl_test(global_limits-time_until
	"realizable ${_slow_until}"
	"time limit reached" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN" TIMEOUT 60
	FLAGS --time-limit 2 REQUIRES bv)

# The elimination of a quantifier sweeps over the bits of its variable. The
# sweep asked its own deadline alone, so these ran on past the limits.
set(_sweep "ex y:bv[32] ex w:bv[32] (y / {7}:bv[32] + x:bv[32] / {7}:bv[32] = {6}:bv[32] && w / {7}:bv[32] + (x + {1}:bv[32]) / {7}:bv[32] = {6}:bv[32])")
set(_sweep_in_time "always (o1[t+1]:bv[32] = o1[t]:bv[32] + {1}:bv[32] && o2[t]:bv[32] / {7}:bv[32] + o1[t]:bv[32] / {7}:bv[32] = {6}:bv[32])")
foreach(_cmd "normalize ${_sweep}" "sat ${_sweep_in_time}"
		"realizable ${_sweep_in_time}")
	string(REGEX MATCH "^[a-z]+" _name "${_cmd}")
	add_repl_test(global_limits-time_sweep_${_name}
		"${_cmd}" "time limit reached .time-limit, 2 s." NO_TRACE
		FAIL_REGEX "%[0-9]+: |UNKNOWN" TIMEOUT 60
		FLAGS --time-limit 2 REQUIRES bv)
	add_repl_test(global_limits-memory_sweep_${_name}
		"${_cmd}" "memory limit reached" NO_TRACE
		FAIL_REGEX "%[0-9]+: |UNKNOWN|bad_alloc" TIMEOUT 60
		FLAGS --memory-limit 64 --time-limit 30 REQUIRES bv)
endforeach()

# A fex or fall of a very wide body is one quantifier per bit of it, each over
# a constant and a value of the body's width: quadratic in the width, with a
# BDD that stays tiny, so neither its node budget nor its deadline saw the
# work, and it ran on until the memory was gone. The limits of the command
# stop it, in the building of the terms and on the bits. At 8 bits the same
# question is answered as before.
add_repl_test(global_limits-time_wide_fex
	"sat (fex x:bv[65535] (x + x)) = {0}:bv[65535]"
	"time limit reached" NO_TRACE
	FAIL_REGEX "%[0-9]+: |UNKNOWN|bad_alloc|out of memory" TIMEOUT 60
	FLAGS --time-limit 2 REQUIRES bv)
add_repl_test(global_limits-time_wide_fall
	"solve (fall x:bv[65535] (x + x)) = {0}:bv[65535]"
	"time limit reached" NO_TRACE
	FAIL_REGEX "%[0-9]+: |:= |UNKNOWN|bad_alloc|out of memory" TIMEOUT 60
	FLAGS --time-limit 2 REQUIRES bv)
add_repl_test(global_limits-time_narrow_fex_control
	"sat (fex x:bv[8] (x + x)) = {254}:bv[8]"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "limit reached|UNKNOWN" TIMEOUT 60
	FLAGS --time-limit 30 REQUIRES bv)

# A run expands the definitions of its specification before its setup, and
# that expansion is under the limits too. The arguments of the two calls in
# each member differ from each other and from those of every other call
# (a sum and a product of the arguments before them: no construction hook
# folds them, as it folds x & x' or x''), so the expansion of the n-th
# member holds 2^n distinct calls and a limit of 1 s stops the expansion of
# f[40], as it stops the same formula under `sat`. Without the limit it runs
# until the timeout of the case. A small member under the same limit is
# expanded and run.
set(_family "f[0](x:bv[8],y:bv[8]) := x. f[n](x:bv[8],y:bv[8]) := f[n-1](x + y, x) + f[n-1](x, x * y).")
add_repl_test(global_limits-time_run_expansion
	"set time-limit 1. ${_family} run 1 steps always f[40](o1[t]:bv[8], o2[t]:bv[8]) = {0}:bv[8]"
	"time limit reached" NO_TRACE
	FAIL_REGEX "o1\\[0\\] :=|UNKNOWN" TIMEOUT 60 REQUIRES bv)
add_repl_test(global_limits-time_run_expansion_small
	"set time-limit 1. ${_family} run 1 steps always f[1](o1[t]:bv[8], o2[t]:bv[8]) = {0}:bv[8]"
	"o1\\[0\\] :=" NO_TRACE
	FAIL_REGEX "limit reached|UNKNOWN" TIMEOUT 60 REQUIRES bv)

# Reading a command counts in its time limit. The parser's time grows faster
# than the square of the number of conjuncts: it reads this conjunction of
# 320 disequalities in 8 s and more on a fast core in an optimized build (120
# of them in 0.8 s), and `whatis` does little more, so only the reading can
# pass a limit of 1 s. A parser that reads the conjunction within the limit
# needs a longer one here.
set(_long "x1 != y1")
foreach(_i RANGE 2 320)
	string(APPEND _long " && x${_i} != y${_i}")
endforeach()
add_repl_test(global_limits-time_reading
	"whatis (${_long})"
	"time limit reached" NO_TRACE
	FAIL_REGEX "node type|%[0-9]+: |UNKNOWN" TIMEOUT 60
	FLAGS --time-limit 1)
# The parser reads a whole line before its commands run, and each command
# counts its share of the reading, in proportion to the length of its text:
# the limit set on the line bounds the reading of the command after it, and
# `sat ex x x = 0`, a short text read beside a long one, is answered. The line
# is read before its limit is set, and a WebAssembly build reads it past the
# timeout of the case (8 s here, more than 60 s there).
if(NOT EMSCRIPTEN)
	add_repl_test(global_limits-time_reading_shared
		"set time-limit 1. whatis (${_long}). sat ex x x = 0"
		"time limit reached.*%[0-9]+: T" NO_TRACE
		FAIL_REGEX "node type|UNKNOWN" TIMEOUT 60)
endif()

# Under a limit a line is read as without one. The parser reads back the
# name a type definition declares while it reads the rest of the line, and
# that reading back moved the place the reading under a limit went on from,
# so no line with a type definition was read under any limit: it was a
# syntax error after `type N0 =`. The line with a type definition, read
# once as a whole and once per command, and a line without one, the
# control, keep their answers.
add_repl_test(global_limits-time_reading_type_definition
	"type N0 = {a: sbf, b: sbf}. sat ex x:N0 (x != 0)"
	"%[0-9]+: T" NO_TRACE
	FAIL_REGEX "Syntax Error|limit reached|UNKNOWN" TIMEOUT 60
	FLAGS --time-limit 30)
add_repl_test(global_limits-time_reading_without_type_definition
	"sat ex x (x = 0)"
	"%[0-9]+: T" NO_TRACE
	FAIL_REGEX "Syntax Error|limit reached|UNKNOWN" TIMEOUT 60
	FLAGS --time-limit 30)

# The reading stops at the limit. The parser takes 8 s and more on a fast
# core to read this conjunction of 320 disequalities. Read as the value of a
# tau input in the first step of a run, whose limit bounds that reading, it
# is answered within 3 s of a limit of 1 s: the start of tau, the position
# the parser was reading and the time a loaded runner adds stay well under
# it. Read as a line, the parser reports the error of the text it stopped
# reading before the line is answered, which took up to 4.2 s in a Devel
# build on a loaded machine. That line holds 640 disequalities, which take
# four times as long to read and more, and is answered within 10 s.
set(_longer "x1 != y1")
foreach(_i RANGE 2 320)
	string(APPEND _longer " && x${_i} != y${_i}")
endforeach()
set(_longest "${_longer}")
foreach(_i RANGE 321 640)
	string(APPEND _longest " && x${_i} != y${_i}")
endforeach()
if(NOT WIN32)
	set(_timing "${CMAKE_CURRENT_SOURCE_DIR}/../check_limit_timing.sh")
	# Preprocessing a wide product can outlast cvc5's own time check.
	# Both a verdict and a model are bounded by the command's clock.
	foreach(_ask "sat ex x, y (${_values})" "solve ${_values}" "run 1 steps always (${_streams}).")
		string(REGEX MATCH "^[a-z]+" _verb "${_ask}")
		add_raw_repl_test(global_limits-time_cvc5_${_verb}
			"${_timing} 2 3 3 ${TAU_RUN} --time-limit 2 -e \"${_ask}\""
			"limit timing: within the margins"
			FAIL_REGEX "past a margin|no message|%[0-9]+: |:= |UNKNOWN|bitvector time limit reached"
			TIMEOUT 60 REQUIRES bv)
	endforeach()
	# The limit of the single question inside solve can end before
	# the command. Only that limit is reported.
	add_raw_repl_test(global_limits-time_cvc5_question
		"${_timing} 2 3 3 ${TAU_RUN} --bv-solve-timeout 2 -e \"solve ${_values}\""
		"bitvector time limit reached.*limit timing: within the margins"
		FAIL_REGEX "past a margin|no message|bounded child|:= |UNKNOWN"
		TIMEOUT 60 REQUIRES bv)
	add_raw_repl_test(global_limits-time_reading_stopped
		"${_timing} 1 10 30 ${TAU_RUN} --time-limit 1 -e \"whatis (${_longest})\""
		"limit timing: within the margins"
		FAIL_REGEX "past a margin|no message|node type|%[0-9]+: "
		TIMEOUT 120)
	set(_value "${CMAKE_CURRENT_BINARY_DIR}/global_limits_long_tau_value.txt")
	file(WRITE "${_value}" "${_longer}\n")
	add_raw_repl_test(global_limits-time_reading_input_stopped
		"${_timing} 1 3 30 ${TAU_RUN} --time-limit 1 -e \"i1 : tau := in file(\\\"${_value}\\\"). run 1 steps always o1[t]:tau = i1[t]:tau\""
		"limit timing: within the margins"
		FAIL_REGEX "past a margin|no message|o1\\[0\\]"
		TIMEOUT 120)
	# After a limit the answer and the end of tau come at once. This command,
	# the normalization of the closed question above, works in tau's own
	# process until the limit. The margins, 1 s
	# for the start of tau, the last check before the limit and the
	# unwinding of the work, and 0.5 s to the end, which only writes the
	# output, hold on a runner seven times as slow.
	add_raw_repl_test(global_limits-time_answered_and_ended_at_once
		"${_timing} 30 1 0.5 ${TAU_RUN} --time-limit 30 -e \"n ${_closed}\""
		"limit timing: within the margins"
		FAIL_REGEX "past a margin|no message|%[0-9]+: [TF]"
		TIMEOUT 120 REQUIRES bv)
endif()

# The time of a run counts from when tau starts to read its spec file, and
# so does that of `tau compile`: the reading stops at the limit. A producer
# that sends nothing for 10 s gets the time limit within a few seconds of
# the limit of 1 s, never an empty spec read after the 10 s, which a run
# answers with nothing and `compile` as empty. `took` is the time tau took,
# in whole seconds. Windows and WebAssembly check the limit only between
# chunks.
if(NOT WIN32 AND NOT EMSCRIPTEN)
	add_raw_repl_test(global_limits-time_reading_spec_file_stopped
		"{ sleep 10; } | { s=$(date +%s); out=$(${TAU_RUN} --time-limit 1 - 2>&1); r=$?; e=$(date +%s); echo \"exit=$r took=$((e - s)) $out\"; }"
		"exit=1 took=[0-6] .*time limit reached"
		FAIL_REGEX "exit=0" TIMEOUT 60)
	add_raw_repl_test(global_limits-time_reading_compiled_spec_stopped
		"d=$(mktemp -d) && { sleep 10; } | { s=$(date +%s); out=$(${TAU_RUN} --time-limit 1 compile - -o \"$d/p\" 2>&1); r=$?; e=$(date +%s); echo \"exit=$r took=$((e - s)) $out\"; }; rm -rf \"$d\""
		"exit=1 took=[0-6] .*time limit reached"
		FAIL_REGEX "Spec file is empty|compiled:" TIMEOUT 60 REQUIRES hostfs)
endif()

# The session goes on: under the same limit the next command is answered, and
# a limit reached twice is answered twice
add_repl_test(global_limits-time_then_answered
	"set time-limit 2. sat ex x, y (${_values}). sat ex x x = 0"
	"time limit reached.*%[0-9]+: T" NO_TRACE
	FAIL_REGEX "UNKNOWN" TIMEOUT 60 REQUIRES bv)
add_repl_test(global_limits-time_reached_twice
	"set time-limit 2. sat ex x, y (${_values}). sat ex x, y (${_values})"
	"time limit reached.*time limit reached" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN" TIMEOUT 60 REQUIRES bv)
add_repl_test(global_limits-memory_then_answered
	"set memory-limit 16. set time-limit 30. sat ex x, y (${_values}). sat ex x x = 0"
	"memory limit reached.*%[0-9]+: T" NO_TRACE
	FAIL_REGEX "UNKNOWN" TIMEOUT 60 REQUIRES bv)
add_repl_test(global_limits-memory_reached_twice
	"set memory-limit 16. set time-limit 30. sat ex x, y (${_values}). solve ${_values}"
	"memory limit reached.*memory limit reached" NO_TRACE
	FAIL_REGEX "%[0-9]+: |UNKNOWN" TIMEOUT 60 REQUIRES bv)
# the control commands are exempt
add_repl_test(global_limits-memory_control_commands
	"set memory-limit 1. get memory-limit. set memory-limit 0"
	"memory-limit: *1\n" NO_TRACE FAIL_REGEX "limit reached")

# Where an allocation fails the session goes on too: the line is answered, by its
# value or by the memory that ran out, and so is the next one. The shell bounds
# the memory. The constant's BDD doubles with each pair, so the memory is full
# while the line is read; the pair of loops fills it with the nodes of formulas
# while the command runs.
# It ended with "terminate called after throwing an instance of 'std::bad_alloc'".
if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN AND NOT TAU_ADDRESS_SANITIZER)
	set(_first "")
	set(_second "")
	set(_pairs "")
	foreach(_i RANGE 21)
		string(APPEND _first "a${_i}&")
		string(APPEND _second "b${_i}&")
		string(APPEND _pairs "|(a${_i}&b${_i})")
	endforeach()
	set(_count "o1[t+1]:bv[32] = o1[t]:bv[32] + {1}:bv[32]")
	set(_sum "(o1[t]:bv[32] + o2[t]:bv[32]) / {7}:bv[32]")
	set(_same "G (o4[t]:sbf = 0)")
	set(_reading "n { (${_first}${_second}1)${_pairs} }:sbf = 0")
	set(_running "sat F !((G (${_count} && ${_sum} = {3}:bv[32]) && ${_same}) <-> (G (${_count} && ${_sum} = {7}:bv[32]) && ${_same}))")
	foreach(_case reading running)
		set(_requires sbf)
		if(_case STREQUAL running)
			set(_requires sbf bv)
		endif()
		add_raw_repl_test(global_limits-no_memory_${_case}_then_answered
			"ulimit -v 1500000 || exit 77; printf '%s\\n' 'set ltl-semantics infinite' '${_${_case}}' 'sat T' | ${TAU_RUN}"
			"%[0-9]+: T" FAIL_REGEX "bad_alloc|terminate" TIMEOUT 300
			REQUIRES ${_requires})
		if(TEST test_repl-global_limits-no_memory_${_case}_then_answered)
			set_tests_properties(test_repl-global_limits-no_memory_${_case}_then_answered
				PROPERTIES SKIP_RETURN_CODE 77)
		endif()
	endforeach()
endif()
