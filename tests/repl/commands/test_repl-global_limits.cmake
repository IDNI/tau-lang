#
# The two limits of a command, time-limit (seconds) and memory-limit (MB):
# a command that reaches one answers that limit, never a verdict and never
# UNKNOWN, and the session answers the next command as before. The control
# commands (get, set, help, ...) are exempt. A run is bounded step by step.
#

include(add_repl_test)

# Pigeonholes: <n> values of <bits> bits that must all differ, with fewer
# than <n> values of that width. No solver refutes these in a reasonable time
# (a minute and more), and the search grows by megabytes a second. <stream>
# names temporal outputs o1[t], ... instead of the variables p1, ....
function(tau_pigeons out n bits stream)
	set(_f "")
	foreach(_i RANGE 1 ${n})
		math(EXPR _from "${_i} + 1")
		if(_from GREATER ${n})
			continue()
		endif()
		foreach(_j RANGE ${_from} ${n})
			if(stream)
				set(_c "o${_i}[t]:bv[${bits}] != o${_j}[t]:bv[${bits}]")
			else()
				set(_c "p${_i}:bv[${bits}] != p${_j}:bv[${bits}]")
			endif()
			if(_f STREQUAL "")
				set(_f "${_c}")
			else()
				string(APPEND _f " && ${_c}")
			endif()
		endforeach()
	endforeach()
	set(${out} "${_f}" PARENT_SCOPE)
endfunction()
# 17 values in 16: sat and solve do not end. 24 values in 32 are satisfiable,
# but normalizing their 276 disequalities takes half a minute and 400 MB.
tau_pigeons(_values 17 4 FALSE)
tau_pigeons(_normalized 24 5 FALSE)
tau_pigeons(_streams 17 4 TRUE)

# Products of 16-bit values under an until, decided through synthesis
set(_slow_bv "(((i1[t]:bv[16] = (o2[t-1]:bv[16] + o1[t]:bv[16])) && (o2[t]:bv[16] != i1[t]:bv[16])) U ((i1[t]:bv[16] = o2[t-1]:bv[16]) || ((o2[t]:bv[16] * o1[t]:bv[16]) < (o1[t]:bv[16] + o1[t]:bv[16]))))")

# Each command family, under each limit: the answer names the limit, and is
# never a verdict, an assignment, a step or UNKNOWN.
set(_cases
	"sat|sat ${_values}"
	"normalize|n ${_normalized}"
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
		FLAGS --memory-limit 16 REQUIRES bv)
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
	"set memory-limit 16. sat ${_values}. sat x = 0"
	"memory limit reached(.|\n)*%[0-9]+: T" NO_TRACE
	FAIL_REGEX "UNKNOWN" TIMEOUT 60 REQUIRES bv)
add_repl_test(global_limits-memory_reached_twice
	"set memory-limit 16. sat ${_values}. n ${_normalized}"
	"memory limit reached(.|\n)*memory limit reached" NO_TRACE
	FAIL_REGEX "%[0-9]+: |UNKNOWN" TIMEOUT 60 REQUIRES bv)
# the control commands are exempt
add_repl_test(global_limits-memory_control_commands
	"set memory-limit 1. get memory-limit. set memory-limit 0"
	"memory-limit: *1\n" NO_TRACE FAIL_REGEX "limit reached")
