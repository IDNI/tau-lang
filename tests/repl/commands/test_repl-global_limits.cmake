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

# Products of 16-bit values under an until, decided through synthesis
set(_slow_bv "(((i1[t]:bv[16] = (o2[t-1]:bv[16] + o1[t]:bv[16])) && (o2[t]:bv[16] != i1[t]:bv[16])) U ((i1[t]:bv[16] = o2[t-1]:bv[16]) || ((o2[t]:bv[16] * o1[t]:bv[16]) < (o1[t]:bv[16] + o1[t]:bv[16]))))")

# Each command family, under each limit: the answer names the limit, and is
# never a verdict, an assignment, a step or UNKNOWN.
set(_cases
	"sat|sat ${_values}"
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
		"${_cmd}" "time limit reached" NO_TRACE
		FAIL_REGEX "%[0-9]+: |:= |no solution|UNKNOWN" TIMEOUT 60
		FLAGS --time-limit 2 REQUIRES bv)
	add_repl_test(global_limits-memory_${_name}
		"${_cmd}" "memory limit reached" NO_TRACE
		FAIL_REGEX "%[0-9]+: |:= |no solution|UNKNOWN" TIMEOUT 60
		FLAGS --memory-limit 16 --time-limit 30 REQUIRES bv)
endforeach()
add_repl_test(global_limits-time_until
	"realizable ${_slow_bv}"
	"time limit reached" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN" TIMEOUT 60
	FLAGS --time-limit 2 REQUIRES bv)

# The session goes on: under the same limit the next command is answered, and
# a limit reached twice is answered twice
add_repl_test(global_limits-time_then_answered
	"set time-limit 2. sat ${_values}. sat x = 0"
	"time limit reached(.|\n)*%[0-9]+: T" NO_TRACE
	FAIL_REGEX "UNKNOWN" TIMEOUT 60 REQUIRES bv)
add_repl_test(global_limits-time_reached_twice
	"set time-limit 2. sat ${_values}. sat ${_values}"
	"time limit reached(.|\n)*time limit reached" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN" TIMEOUT 60 REQUIRES bv)
add_repl_test(global_limits-memory_then_answered
	"set memory-limit 16. set time-limit 30. sat ${_values}. sat x = 0"
	"memory limit reached(.|\n)*%[0-9]+: T" NO_TRACE
	FAIL_REGEX "UNKNOWN" TIMEOUT 60 REQUIRES bv)
add_repl_test(global_limits-memory_reached_twice
	"set memory-limit 16. set time-limit 30. sat ${_values}. solve ${_values}"
	"memory limit reached(.|\n)*memory limit reached" NO_TRACE
	FAIL_REGEX "%[0-9]+: |UNKNOWN" TIMEOUT 60 REQUIRES bv)
# the control commands are exempt
add_repl_test(global_limits-memory_control_commands
	"set memory-limit 1. get memory-limit. set memory-limit 0"
	"memory-limit: *1\n" NO_TRACE FAIL_REGEX "limit reached")
