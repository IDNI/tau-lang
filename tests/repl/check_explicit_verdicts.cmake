# The verdicts of the `explicit` rewrite (src/early_time.h) over a corpus:
# for each line `<command> <verdict> [refused] | <formula>` of CORPUS, today's
# engine gives <verdict> to the formula; then either `explicit` refuses it
# (refused), or the printed rewrite gets the same verdict and a second
# rewrite prints it unchanged. `valid` lines are rewritten by explicit_valid.
# A CMake script so the case needs no shell.
# Usage: cmake -DTAU=<tau> -DCORPUS=<file> -P this. With -DTAU_SCRIPT=<f>
# instead of TAU, the stand-in `cmake -P <f>` answers (the self-test).
if(TAU_SCRIPT)
	set(TAU "${CMAKE_COMMAND};-P;${TAU_SCRIPT};--")
endif()
if(NOT TAU OR NOT CORPUS)
	message(FATAL_ERROR "usage: -DTAU=<tau> -DCORPUS=<file> "
		"-P check_explicit_verdicts.cmake")
endif()

# the output of `tau -e <cmd>`; with err, its standard output goes to out
# and its standard error to err
function(tau_run out cmd)
	execute_process(COMMAND ${TAU} --color false --benchmarks false -e "${cmd}"
		OUTPUT_VARIABLE _o ERROR_VARIABLE _e TIMEOUT 600)
	if(ARGC GREATER 2)
		set(${out} "${_o}" PARENT_SCOPE)
		set(${ARGV2} "${_e}" PARENT_SCOPE)
	else()
		set(${out} "${_o}${_e}" PARENT_SCOPE)
	endif()
endfunction()

# the verdict (`T`, `F`, `UNKNOWN`) of `tau -e <cmd>`, or the output; one
# command gives one numbered answer, so two are no verdict, whatever the
# second says (seventh review: `%1: F` followed by `%2: T` passed for F;
# eighth review: so did `%1: F` followed by `%2: x = 0`)
function(tau_verdict out cmd)
	tau_run(_o "${cmd}")
	string(REGEX MATCHALL "%[0-9]+: [^\n]*" _all "${_o}")
	list(LENGTH _all _n)
	if(_n GREATER 1)
		set(${out} "several verdicts: ${_all}" PARENT_SCOPE)
	elseif(_o MATCHES "%[0-9]+: ([A-Z]+)")
		set(${out} "${CMAKE_MATCH_1}" PARENT_SCOPE)
	else()
		set(${out} "no verdict: ${_o}" PARENT_SCOPE)
	endif()
endfunction()

# the printed rewrite: the last line of the output that is no tree dump
# and no message such as `(Warning) ...`
function(tau_rewrite out cmd)
	tau_run(_so "${cmd}" _se)
	set(_o "${_so}${_se}")
	string(REPLACE ";" "\;" _o "${_o}")
	string(REPLACE "\n" ";" _lines "${_o}")
	set(_r "")
	foreach(_l IN LISTS _lines)
		if(NOT _l STREQUAL "" AND NOT _l MATCHES "^[ \t]"
			AND NOT _l MATCHES "^\\([A-Za-z]+\\)")
			set(_r "${_l}")
		endif()
	endforeach()
	# a refusal stands alone: a rewrite printed after it (the last line
	# is then not the refusal) is no refusal (fifth review)
	# The two streams are read apart: a refusal on standard error and a
	# rewrite on standard output are a refusal followed by a rewrite,
	# whatever order they arrive in (sixth review).
	set(_printed "")
	string(REPLACE ";" "\;" _so "${_so}")
	string(REPLACE "\n" ";" _solines "${_so}")
	foreach(_l IN LISTS _solines)
		if(_l MATCHES "\\.$" AND NOT _l MATCHES "^[ \t]"
			AND NOT _l MATCHES "^\\([A-Za-z]+\\)"
			AND NOT _l MATCHES "not rewritten")
			set(_printed "${_l}")
		endif()
	endforeach()
	if(_o MATCHES "not rewritten")
		if(_printed)
			set(_r "REFUSED, then printed ${_printed}")
		elseif(_r MATCHES "not rewritten")
			set(_r "REFUSED")
		else()
			set(_r "REFUSED, then printed ${_r}")
		endif()
	endif()
	set(${out} "${_r}" PARENT_SCOPE)
endfunction()

# what a build that cannot start ltlsynt (wasm) answers for a formula only
# the synthesis backend decides
set(_no_synthesis "no process model is available under this build|cannot start other programs, so it cannot run ltlsynt")

file(STRINGS "${CORPUS}" _corpus)
set(_bad "")
set(_n 0)
set(_other_build 0)
foreach(_line IN LISTS _corpus)
	if(_line STREQUAL "" OR _line MATCHES "^#")
		continue()
	endif()
	if(NOT _line MATCHES "^([a-z]+) ([A-Z]+)( refused)? \\| (.*)$")
		message(FATAL_ERROR "bad corpus line: ${_line}")
	endif()
	set(_cmd "${CMAKE_MATCH_1}")
	set(_want "${CMAKE_MATCH_2}")
	set(_refused "${CMAKE_MATCH_3}")
	set(_f "${CMAKE_MATCH_4}")
	set(_ex explicit)
	if(_cmd STREQUAL "valid")
		set(_ex explicit_valid)
	endif()
	tau_verdict(_today "${_cmd} ${_f}")
	# a case of another build: a formula over a type the configured pack
	# does not hold (bv[1] where the pack has no bv), or one that only the
	# synthesis backend decides, in a build that cannot start it (wasm)
	if(_today MATCHES "the type [^ ]+ is not one of "
	   OR _today MATCHES "${_no_synthesis}")
		math(EXPR _other_build "${_other_build} + 1")
		continue()
	endif()
	math(EXPR _n "${_n} + 1")
	if(NOT _today STREQUAL _want)
		string(APPEND _bad "\n${_f}: today ${_today}, the corpus says ${_want}")
		continue()
	endif()
	tau_rewrite(_r "${_ex} ${_f}")
	if(_refused)
		if(NOT _r STREQUAL "REFUSED")
			string(APPEND _bad "\n${_f}: rewritten to ${_r}, not refused")
		endif()
		continue()
	endif()
	if(_r STREQUAL "REFUSED" OR NOT _r MATCHES "\\.$")
		string(APPEND _bad "\n${_f}: no rewrite (${_r})")
		continue()
	endif()
	string(REGEX REPLACE "\\.$" "" _r "${_r}")
	tau_verdict(_after "${_cmd} ${_r}")
	if(_after MATCHES "${_no_synthesis}")
		math(EXPR _n "${_n} - 1")
		math(EXPR _other_build "${_other_build} + 1")
		continue()
	endif()
	if(NOT _after STREQUAL _want)
		string(APPEND _bad "\n${_f}: ${_want}, its rewrite ${_r}: ${_after}")
	endif()
	tau_rewrite(_again "${_ex} ${_r}")
	if(NOT _again STREQUAL "${_r}.")
		string(APPEND _bad "\n${_f}: the rewrite ${_r} is rewritten again to ${_again}")
	endif()
endforeach()
if(_bad)
	message(FATAL_ERROR "explicit over ${CORPUS}:${_bad}")
endif()
message(STATUS "explicit over ${_n} formulas: same verdicts, idempotent; "
	"${_other_build} this build cannot decide left out")
