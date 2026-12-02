# The printer's round trip: what tau prints must read back as what it printed.
#
# For each line of the corpus (print_roundtrip.tsv) the formula F is entered
# and printed three ways: echoed, normalized (`n F`) and in disjunctive normal
# form (`dnf F`). Each printed text P, read on its own in a fresh tau,
#   - must parse and print as P again,
#   - must be equivalent to F: `valid (P) <-> (F)` for a formula, `valid
#     (P) = (F)` for a term (`valid G((P) <-> (F))` when tau asks for a
#     temporal scope), and
#   - for a formula, `sat P` must answer what `sat F` answers. A text that
#     drops a type reads back over tau; this catches it where the joint
#     typing of `valid (P) <-> (F)` would give P the types of F.
#
# The printed texts must also be a function of the formula alone (the
# owner's determinism rule): a second fresh tau, and a tau that first runs
# unrelated commands (quantifiers, normal forms, other variables), print
# the same three texts. A line whose texts depend on the session is marked
# `known session` (with its other causes, if any).
#
# A corpus line is: expectation <TAB> kind <TAB> setup <TAB> formula, where
# kind is `w` (formula) or `b` (term), setup the definitions F needs (or
# empty), and expectation `ok` or `known <cause>`: a printed text of F is
# known not to read back. A `known` line whose texts all read back fails too,
# so that the fix of a cause removes its marks.
#
# Usage: cmake -DTAU=<tau> -DCORPUS=<tsv> [-DFIRST=<n>] [-DLAST=<n>] -P this
# (lines FIRST to LAST, 1-based, of the corpus without its comment lines).
# A CMake script, so the case needs no shell.
cmake_minimum_required(VERSION 3.22.1)
if(NOT TAU OR NOT CORPUS)
	message(FATAL_ERROR "usage: -DTAU=<tau> -DCORPUS=<tsv>")
endif()
if(NOT FIRST)
	set(FIRST 1)
endif()
if(NOT LAST)
	set(LAST 1000000)
endif()

# The history entries (`%N: text`) that tau printed for the command line
# @p line, in order, written into the variables <prefix>_1, <prefix>_2, ...
# and their number into <prefix>_n. Lists are avoided: a formula holds
# brackets, which CMake's list commands do not leave alone.
function(rt_run prefix line)
	execute_process(COMMAND "${TAU}" -e "${line}"
		OUTPUT_VARIABLE _out ERROR_VARIABLE _err TIMEOUT 120)
	set(_rest "\n${_out}")
	set(_n 0)
	while(TRUE)
		string(FIND "${_rest}" "\n%" _p)
		if(_p EQUAL -1)
			break()
		endif()
		math(EXPR _p "${_p} + 1")
		string(SUBSTRING "${_rest}" ${_p} -1 _rest)
		if(_rest MATCHES "^%[0-9]+: ([^\n]*)")
			math(EXPR _n "${_n} + 1")
			set(${prefix}_${_n} "${CMAKE_MATCH_1}" PARENT_SCOPE)
		endif()
	endwhile()
	set(${prefix}_n ${_n} PARENT_SCOPE)
endfunction()

# Unrelated commands run before a formula in the determinism check: they
# intern other names, binders, constants and streams first.
set(_rt_unrelated "ex y all z (y & z' = 0 && w x v = 0). n (b c d = 0 || e f = 0) && ex u u = q. all k:sbf (k = 0 || k != 0). dnf (s | t) r = 0 && G (o3[t] = 1). n ex a:bv[2] (a + { 1 }:bv[2] = c:bv[2]).")

file(READ "${CORPUS}" _corpus)
string(APPEND _corpus "\n")
set(_index 0)
set(_failed 0)
set(_checked 0)
while(TRUE)
	string(FIND "${_corpus}" "\n" _eol)
	if(_eol EQUAL -1)
		break()
	endif()
	string(SUBSTRING "${_corpus}" 0 ${_eol} _row)
	math(EXPR _eol "${_eol} + 1")
	string(SUBSTRING "${_corpus}" ${_eol} -1 _corpus)
	if(_row STREQUAL "" OR _row MATCHES "^#")
		continue()
	endif()
	math(EXPR _index "${_index} + 1")
	if(_index LESS FIRST OR _index GREATER LAST)
		continue()
	endif()
	if(NOT _row MATCHES "^([^\t]+)\t([wb])\t([^\t]*)\t([^\t]+)$")
		message(SEND_ERROR "line ${_index}: malformed: ${_row}")
		math(EXPR _failed "${_failed} + 1")
		continue()
	endif()
	set(_expect "${CMAKE_MATCH_1}")
	set(_kind "${CMAKE_MATCH_2}")
	set(_setup "${CMAKE_MATCH_3}")
	set(_fm "${CMAKE_MATCH_4}")
	set(_pre "")
	if(NOT _setup STREQUAL "")
		set(_pre "${_setup} ")
	endif()
	math(EXPR _checked "${_checked} + 1")

	rt_run(_p "${_pre}${_fm}. n ${_fm}. dnf ${_fm}")
	if(NOT _p_n EQUAL 3)
		message(SEND_ERROR "line ${_index}: `${_fm}` is not read or printed (${_p_n} results)")
		math(EXPR _failed "${_failed} + 1")
		continue()
	endif()
	# the same texts in a second fresh run and after unrelated commands
	set(_session "")
	foreach(_which fresh after)
		set(_run "${_pre}")
		if(_which STREQUAL "after")
			set(_run "${_pre}${_rt_unrelated} ")
		endif()
		rt_run(_d "${_run}${_fm}. n ${_fm}. dnf ${_fm}")
		math(EXPR _d_first "${_d_n} - 2")
		set(_same TRUE)
		if(_d_n LESS 3)
			set(_same FALSE)
		else()
			foreach(_k 1 2 3)
				math(EXPR _j "${_d_first} + ${_k} - 1")
				if(NOT _d_${_j} STREQUAL _p_${_k})
					set(_same FALSE)
				endif()
			endforeach()
		endif()
		if(NOT _same)
			set(_texts "")
			foreach(_k 1 2 3)
				math(EXPR _j "${_d_first} + ${_k} - 1")
				string(APPEND _texts " `${_d_${_j}}`")
			endforeach()
			string(APPEND _session "\n  ${_which} run: `${_run}${_fm}. n ${_fm}. dnf ${_fm}` prints${_texts}, a fresh run `${_p_1}` `${_p_2}` `${_p_3}`")
		endif()
	endforeach()

	set(_satF "")
	if(_kind STREQUAL "w")
		rt_run(_s "${_pre}sat ${_fm}")
		if(_s_n EQUAL 1)
			set(_satF "${_s_1}")
		endif()
	endif()

	set(_problems "")
	set(_seen "")
	foreach(_k 1 2 3)
		set(_P "${_p_${_k}}")
		if(_k EQUAL 1)
			set(_path "echo")
		elseif(_k EQUAL 2)
			set(_path "n")
		else()
			set(_path "dnf")
		endif()
		# a text already checked, or a truth value or bit, needs no check
		string(FIND "${_seen}" "\n${_P}\n" _dup)
		if(NOT _dup EQUAL -1 OR _P MATCHES "^[TF01]$")
			continue()
		endif()
		string(APPEND _seen "\n${_P}\n")

		rt_run(_r "${_pre}${_P}")
		if(NOT _r_n EQUAL 1)
			string(APPEND _problems "\n  ${_path}: `${_P}` does not read back")
			continue()
		endif()
		if(NOT _r_1 STREQUAL _P)
			string(APPEND _problems "\n  ${_path}: `${_P}` reads back as `${_r_1}`")
		endif()
		if(_kind STREQUAL "w")
			rt_run(_v "${_pre}valid (${_P}) <-> (${_fm})")
			if(NOT _v_n EQUAL 1)
				rt_run(_v "${_pre}valid G((${_P}) <-> (${_fm}))")
			endif()
		else()
			rt_run(_v "${_pre}valid (${_P}) = (${_fm})")
		endif()
		if(NOT _v_n EQUAL 1 OR NOT _v_1 STREQUAL "T")
			set(_verdict "no answer")
			if(_v_n EQUAL 1)
				set(_verdict "${_v_1}")
			endif()
			string(APPEND _problems "\n  ${_path}: `${_P}` is not equivalent to the formula (${_verdict})")
		endif()
		if(_satF MATCHES "^[TF]$")
			rt_run(_q "${_pre}sat ${_P}")
			if(_q_n EQUAL 1 AND _q_1 MATCHES "^[TF]$"
					AND NOT _q_1 STREQUAL _satF)
				string(APPEND _problems "\n  ${_path}: sat `${_P}` is ${_q_1}, sat of the formula ${_satF}")
			endif()
		endif()
	endforeach()

	# the marks: `known session` for a line whose texts depend on the
	# session, `known <cause>` for any other cause, for a text that does
	# not read back
	set(_want_session FALSE)
	set(_want_readback FALSE)
	if(_expect MATCHES "^known (.*)$")
		set(_causes " ${CMAKE_MATCH_1} ")
		if(_causes MATCHES " session ")
			set(_want_session TRUE)
		endif()
		string(REPLACE " session " " " _causes "${_causes}")
		if(NOT _causes STREQUAL " ")
			set(_want_readback TRUE)
		endif()
	endif()
	set(_bad "")
	if(NOT _problems STREQUAL "" AND NOT _want_readback)
		string(APPEND _bad "${_problems}")
	elseif(_problems STREQUAL "" AND _want_readback)
		string(APPEND _bad "\n  marked `${_expect}`, and its texts read back now: remove the mark")
	endif()
	if(NOT _session STREQUAL "" AND NOT _want_session)
		string(APPEND _bad "${_session}")
	elseif(_session STREQUAL "" AND _want_session)
		string(APPEND _bad "\n  marked `session`, and it prints the same in every run now: remove the mark")
	endif()
	if(NOT _bad STREQUAL "")
		message(SEND_ERROR "line ${_index}: `${_fm}`:${_bad}")
		math(EXPR _failed "${_failed} + 1")
	elseif(NOT _expect STREQUAL "ok")
		message(STATUS "line ${_index}: `${_fm}`: ${_expect}, as marked")
	endif()
endwhile()

message(STATUS "print round trip: ${_checked} formulas checked, ${_failed} failed")
if(_failed GREATER 0)
	message(FATAL_ERROR "print round trip: ${_failed} of ${_checked} failed")
endif()
