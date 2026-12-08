#
# The two limits of a command, time-limit (seconds) and memory-limit (MB):
# a command that reaches one answers that limit, never a verdict and never
# UNKNOWN, and the session answers the next command as before. The control
# commands (get, set, help, ...) are exempt. A run is bounded step by step.
#

include(add_repl_test)

# Products of 16-bit values under an until: no decider ends in seconds.
set(_slow_bv "(((i1[t]:bv[16] = (o2[t-1]:bv[16] + o1[t]:bv[16])) && (o2[t]:bv[16] != i1[t]:bv[16])) U ((i1[t]:bv[16] = o2[t-1]:bv[16]) || ((o2[t]:bv[16] * o1[t]:bv[16]) < (o1[t]:bv[16] + o1[t]:bv[16]))))")

# --- the time limit ------------------------------------------------------------
foreach(_cmd sat realizable unrealizable)
	add_repl_test(global_limits-time_${_cmd}
		"${_cmd} ${_slow_bv}"
		"time limit reached" NO_TRACE
		FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN" TIMEOUT 60
		FLAGS --time-limit 3 REQUIRES bv)
endforeach()
add_repl_test(global_limits-time_run
	"run 2 steps ${_slow_bv}."
	"time limit reached" NO_TRACE
	FAIL_REGEX ":= |UNKNOWN" TIMEOUT 60
	FLAGS --time-limit 3 REQUIRES bv)
# the next command is answered, and nothing the stopped one computed serves
# it: asked again under no limit, the same question is not answered from a
# memo of the stopped one
add_repl_test(global_limits-time_then_answered
	"set time-limit 2. sat ${_slow_bv}. set time-limit 0. sat x = 0"
	"time limit reached(.|\n)*: T" NO_TRACE
	FAIL_REGEX "UNKNOWN" TIMEOUT 60 REQUIRES bv)
add_repl_test(global_limits-time_reached_twice
	"set time-limit 2. sat ${_slow_bv}. sat ${_slow_bv}"
	"time limit reached(.|\n)*time limit reached" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN" TIMEOUT 60 REQUIRES bv)

# --- the memory limit ----------------------------------------------------------
# tau holds more than 1 MB before any command: each command answers the
# limit at once
foreach(_case
		"sat|sat x = 0"
		"normalize|n x = 0 && y = 0"
		"solve|solve x = 0"
		"realizable|realizable F (o1[t] = 1)"
		"run|run 1 steps always o1[t] = 0.")
	string(REPLACE "|" ";" _f "${_case}")
	list(GET _f 0 _name)
	list(GET _f 1 _cmd)
	add_repl_test(global_limits-memory_${_name}
		"${_cmd}" "memory limit reached" NO_TRACE
		FAIL_REGEX ": [TF]\n|:= |UNKNOWN"
		FLAGS --memory-limit 1)
endforeach()
add_repl_test(global_limits-memory_then_answered
	"set memory-limit 1. sat x = 0. set memory-limit 0. sat x = 0"
	"memory limit reached(.|\n)*: T" NO_TRACE FAIL_REGEX "UNKNOWN")
# the control commands are exempt
add_repl_test(global_limits-memory_control_commands
	"set memory-limit 1. get memory-limit. set memory-limit 0"
	"memory-limit: *1\n" NO_TRACE FAIL_REGEX "limit reached")
