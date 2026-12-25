# The printer's round trip: what tau prints must read back as what it printed.
#
# A corpus line (print_roundtrip.tsv) is
#   expectation <TAB> kind <TAB> setup <TAB> formula [<TAB> paths [<TAB> functions]]
# functions declares the free functions for decisions alone, as in
# `h:bf<sbf>[1->1]`. The printer and the reader see the original open text.
# kind is `w` (formula) or `b` (term); setup is the definitions the formula
# needs; paths are the commands whose printed text is checked, separated by
# spaces (default `echo n dnf`):
#   echo n dnf qelim  the result of `F`, `n F`, `dnf F`, `qelim F`;
#   explain core      the core printed by `explain F`, `unrealizable_core F`;
#   display           the whole line F (with its own history references),
#                     whose answers must not depend on `-c` and `-H`.
#
# For each path X and printed text P, every run must answer completely: exit
# status 0 (with --error-quits), no error, one result line for the command and
# no continuation line. Then:
#   X:input    the command itself does not answer so;
#   X:unread   P read alone in a fresh tau does not answer so;
#   X:reprint  P read alone prints as another text;
#   X:tree     P read alone and printed with --print-types differs from the
#              result of the command printed with --print-types: the text
#              reads back to another tree or with other types (bound names
#              are compared up to renaming);
#   X:equiv    `valid (P) <-> (F)` (`valid (P) = (F)` for a term) is not T
#              (echo, n, dnf, qelim only): this catches texts that print two
#              different trees the same, a captured name for one;
#   X:core     a core of explain or unrealizable_core read back is not
#              unrealizable (`realizable P` is not F);
#   X:typed    the result printed with --print-types, or P read alone and
#              printed with --print-types, does not answer;
#   X:sat      `sat P` does not answer as `sat F` does: the same verdict, or
#              no verdict for both (an UNKNOWN, an unresolved call);
#   X:session  the command prints another P in a second fresh tau or after
#              unrelated commands (Tau's determinism rule);
#   display:differs  the answers of the line change with -c and -H.
# The expectation is `ok`, or `known <cause> X:symptom ...`: the observed
# symptoms must be exactly those listed (in any order), so an unrelated failure does not
# satisfy a mark, and a fix that removes a symptom must remove its mark.
#
# Usage: cmake -DTAU=<tau> -DCORPUS=<tsv> [-DFIRST=<n>] [-DLAST=<n>]
#              [-DRECORD=1] -P this
# (lines FIRST to LAST, 1-based, of the corpus without its comment lines;
# RECORD prints the observed symptoms of every line instead of failing).
# cmake -DSELFTEST=1 -P this reads printed outputs of a Release and of a
# Devel build, written below, and needs no tau.
# A CMake script, so the case needs no shell. List commands are avoided: a
# formula holds brackets and semicolons are not expected, but CMake's list
# commands do not leave brackets alone.
cmake_minimum_required(VERSION 3.22.1)
if(NOT SELFTEST AND (NOT TAU OR NOT CORPUS))
	message(FATAL_ERROR "usage: -DTAU=<tau> -DCORPUS=<tsv>")
endif()
if(NOT FIRST)
	set(FIRST 1)
endif()
if(NOT LAST)
	set(LAST 1000000)
endif()
string(ASCII 27 _rt_esc)

# Unrelated commands run before a formula in the determinism check: they
# intern other names, binders, constants and streams first.
set(_rt_unrelated "ex y all z (y & z' = 0 && w x v = 0). n (b c d = 0 || e f = 0) && ex u u = q. all k:sbf (k = 0 || k != 0). dnf (s | t) r = 0 && G (o3[t] = 1). n ex a:bv[2] (a + { 1 }:bv[2] = c:bv[2]).")

# rt_parse(prefix rc out err line): reads what tau printed for the command
# line (exit status rc, standard output out, error output err) and sets
#   <prefix>_ok    TRUE when it exited 0 and printed no error
#   <prefix>_n     the number of results, <prefix>_1 ... their texts: a
#                  history entry `%N: text`, the core line after
#                  `unrealizable core:`, or the core that a trailing
#                  unrealizable_core prints as a line of its own; a result
#                  followed by a line of its own (a continuation) makes _ok
#                  FALSE
#   <prefix>_why   what was wrong, for the report
# A Devel build prints the tree of each command and of its result (a line
# `tree: ...` or `result tree: ...`, lines indented by tabs, an empty line);
# a Release build does not. Those trees are removed first, so that both
# builds are read alike.
function(rt_parse prefix rc out err line)
	set(_ok TRUE)
	set(_why "")
	if(NOT rc STREQUAL "0")
		set(_ok FALSE)
		set(_why "exit ${rc}")
	endif()
	string(REPLACE "${_rt_esc}" "" _o "${out}")
	string(REGEX REPLACE "\\[[0-9;]*m" "" _o "${_o}")
	# each tree with the end of its last line; the empty line after it
	# then ends the line before the tree
	string(REGEX REPLACE "\n(result )?tree: [^\n]*(\n\t[^\n]*)*\n" ""
		_o "\n${_o}")
	# no output at all (a run the TIMEOUT of rt_run stopped): the exit
	# check above already fails the row and names its exit
	string(LENGTH "${_o}" _olen)
	if(_olen GREATER 0)
		string(SUBSTRING "${_o}" 1 -1 _o)
	endif()
	string(REPLACE "${_rt_esc}" "" _e "${err}")
	string(REGEX REPLACE "\\[[0-9;]*m" "" _e "${_e}")
	set(_clean "${_o}\n${_e}")
	if(_clean MATCHES "(^|\n)[^\n]*([Ee]rror|Unexpected|refused|failed)[^\n]*")
		set(_ok FALSE)
		string(STRIP "${CMAKE_MATCH_0}" _m)
		set(_why "${_why} `${_m}`")
	endif()
	# a trailing unrealizable_core prints its core as lines of their own,
	# right after the last result of the commands before it
	set(_core FALSE)
	if(line MATCHES "unrealizable_core [^.]*$")
		set(_core TRUE)
	endif()
	set(_rest "\n${_o}\n")
	set(_n 0)
	set(_bare "")
	while(TRUE)
		string(FIND "${_rest}" "\n" _p)
		if(_p EQUAL -1)
			break()
		endif()
		math(EXPR _p "${_p} + 1")
		string(SUBSTRING "${_rest}" ${_p} -1 _rest)
		string(FIND "${_rest}" "\n" _e)
		if(_e EQUAL -1)
			break()
		endif()
		string(SUBSTRING "${_rest}" 0 ${_e} _ln)
		set(_text "")
		set(_is FALSE)
		# unrealizable_core prints its core as a line of its own
		if(_ln MATCHES "^[^\t%\[ ]" AND NOT _ln MATCHES
				"^(unrealizable core:|no counter-strategy|environment counter-strategy|any inputs|Quit)")
			set(_bare "${_ln}")
		endif()
		if(_ln MATCHES "^%[0-9]+(/%[-0-9]*)?: (.*)$")
			set(_text "${CMAKE_MATCH_2}")
			set(_is TRUE)
		elseif(_ln STREQUAL "unrealizable core:")
			# the core is the next line, indented by two spaces
			math(EXPR _q "${_e} + 1")
			string(SUBSTRING "${_rest}" ${_q} -1 _after)
			if(_after MATCHES "^  ([^\n]*)")
				set(_text "${CMAKE_MATCH_1}")
				set(_is TRUE)
				string(FIND "${_after}" "\n" _e2)
				math(EXPR _e "${_e} + 1 + ${_e2}")
			endif()
		endif()
		if(_is)
			math(EXPR _n "${_n} + 1")
			set(${prefix}_${_n} "${_text}" PARENT_SCOPE)
			# the line after a result belongs to the next answer or is
			# empty; anything else continues it, but for the core of a
			# trailing unrealizable_core after the last result
			math(EXPR _q "${_e} + 1")
			string(SUBSTRING "${_rest}" ${_q} -1 _after)
			set(_next "")
			if(_after MATCHES "^([^\n]+)")
				set(_next "${CMAKE_MATCH_1}")
			endif()
			if(_core AND NOT _after MATCHES "\n%[0-9]+(/%[-0-9]*)?: ")
				set(_next "")
			endif()
			if(NOT _next STREQUAL "" AND NOT _next MATCHES
					"^(%|unrealizable core:|\\[|no counter-strategy|environment counter-strategy|Quit)")
				set(_ok FALSE)
				set(_why "${_why} continuation `${_next}`")
			endif()
		endif()
	endwhile()
	# the core of unrealizable_core, the last command of its line, is its
	# last result
	if(NOT _bare STREQUAL "" AND _core)
		math(EXPR _n "${_n} + 1")
		set(${prefix}_${_n} "${_bare}" PARENT_SCOPE)
	endif()
	set(${prefix}_n ${_n} PARENT_SCOPE)
	set(${prefix}_ok ${_ok} PARENT_SCOPE)
	set(${prefix}_why "${_why}" PARENT_SCOPE)
endfunction()

# rt_run(prefix "<flags>" line): runs tau on the command line and sets
# what rt_parse sets
function(rt_run prefix flags line)
	separate_arguments(_f UNIX_COMMAND "${flags}")
	execute_process(COMMAND "${TAU}" --benchmarks false --error-quits
			${_f} -e "${line}"
		RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err
		TIMEOUT 120)
	rt_parse(_p "${_rc}" "${_out}" "${_err}" "${line}")
	# the free variables a decision refuses the line for
	set(_p_free "")
	if("${_out}${_err}" MATCHES
		"([A-Za-z_][A-Za-z0-9_, ]*) (is a free variable|are free variables): ")
			set(_p_free "${CMAKE_MATCH_1}")
	endif()
	foreach(_v ok n why free)
		set(${prefix}_${_v} "${_p_${_v}}" PARENT_SCOPE)
	endforeach()
	if(_p_n GREATER 0)
		foreach(_k RANGE 1 ${_p_n})
			set(${prefix}_${_k} "${_p_${_k}}" PARENT_SCOPE)
		endforeach()
	endif()
endfunction()

# Runs `<cmd> <text>` for sat or valid, whose variables are bound: a decision
# refuses a free one and names it. They are bound in front, or written as
# constants where that gives no verdict: a quantifier in front of a temporal
# operator is decided for finite types only. A name is compared as a string: the
# name `n` alone counts as false in if().
function(rt_decide prefix pre cmd functions text)
	set(_q "ex")
	if(cmd STREQUAL "valid")
		set(_q "all")
	endif()
	# Bind the same functions on both sides before asking which elements
	# remain free. A call cannot be replaced by an individual constant.
	if(NOT functions STREQUAL "")
		set(text "${_q} ${functions} (${text})")
	endif()
	rt_run(_p "" "${pre}${cmd} ${text}")
	if(NOT _p_ok AND NOT _p_free STREQUAL "")
		set(_names "${_p_free}")
		rt_run(_p "" "${pre}${cmd} ${_q} ${_names} (${text})")
		if(NOT _p_ok)
			string(REPLACE ", " ";" _names "${_names}")
			foreach(_nm IN LISTS _names)
				# twice, as matches of one pass cannot overlap
				foreach(_i 1 2)
					string(REGEX REPLACE "(^|[^A-Za-z0-9_<:.])${_nm}([^A-Za-z0-9_>]|$)"
						"\\1<:${_nm}>\\2" text "${text}")
				endforeach()
			endforeach()
			rt_run(_p "" "${pre}${cmd} ${text}")
		endif()
	endif()
	foreach(_v ok n why)
		set(${prefix}_${_v} "${_p_${_v}}" PARENT_SCOPE)
	endforeach()
	if(_p_n GREATER 0)
		foreach(_k RANGE 1 ${_p_n})
			set(${prefix}_${_k} "${_p_${_k}}" PARENT_SCOPE)
		endforeach()
	endif()
endfunction()

# The text @p in with the names bound by all, ex, fall and fex replaced by
# _v1, _v2, ... in order of their binders: two texts that differ only in
# bound names are then equal.
function(rt_canon out in)
	set(_s "${in}")
	set(_scan "${in}")
	set(_k 0)
	set(_seen "|")
	while(_scan MATCHES "(^|[ (!])(all|ex|fall|fex) ([A-Za-z_][A-Za-z0-9_]*)")
		set(_name "${CMAKE_MATCH_3}")
		string(FIND "${_scan}" "${CMAKE_MATCH_0}" _at)
		string(LENGTH "${CMAKE_MATCH_0}" _len)
		math(EXPR _at "${_at} + ${_len}")
		string(SUBSTRING "${_scan}" ${_at} -1 _scan)
		# a list `ex b2, b1 ...` binds every name of it
		set(_names "${_name}")
		while(_scan MATCHES "^(:[^ ,]+)?, ([A-Za-z_][A-Za-z0-9_]*)")
			string(APPEND _names "|${CMAKE_MATCH_2}")
			string(LENGTH "${CMAKE_MATCH_0}" _len)
			string(SUBSTRING "${_scan}" ${_len} -1 _scan)
		endwhile()
		string(REPLACE "|" ";" _names "${_names}")
		foreach(_nm IN LISTS _names)
			string(FIND "${_seen}" "|${_nm}|" _dup)
			if(NOT _dup EQUAL -1)
				continue()
			endif()
			string(APPEND _seen "${_nm}|")
			math(EXPR _k "${_k} + 1")
			# whole names only; twice, as matches of one pass cannot overlap
			foreach(_i 1 2)
				string(REGEX REPLACE "(^|[^A-Za-z0-9_])${_nm}([^A-Za-z0-9_]|$)"
					"\\1_v${_k}\\2" _s "${_s}")
			endforeach()
		endforeach()
	endwhile()
	set(${out} "${_s}" PARENT_SCOPE)
endfunction()

function(rt_cmd out path fm)
	if(path STREQUAL "echo")
		set(${out} "${fm}" PARENT_SCOPE)
	elseif(path STREQUAL "core")
		set(${out} "unrealizable_core ${fm}" PARENT_SCOPE)
	else()
		set(${out} "${path} ${fm}" PARENT_SCOPE)
	endif()
endfunction()

# The self-test: rt_parse reads what both builds print alike. A Release
# build prints the core of a trailing unrealizable_core right after the
# result before it, which is no continuation of that result (the Devel
# build hid this: the tree of the command came in between).
if(SELFTEST)
	set(_core "(bv[2]) 1:bv[1] != { 1 }:bv[2]")
	set(_ucore "unrealizable_core (bv[2])1:bv[1]!={1}")
	set(_tree "tree: history_store_cmd\n\twff\n\t\tbf_eq :untyped\n\n")
	# rt_expect(what line out ok n last): rt_parse of out, printed for the
	# command line, answers ok, n results, the last one being last
	function(rt_expect what line out ok n last)
		rt_parse(_x 0 "${out}" "" "${line}")
		set(_got "${_x_ok} ${_x_n}")
		if(_x_n GREATER 0)
			string(APPEND _got " `${_x_${_x_n}}`")
		endif()
		set(_want "${ok} ${n} `${last}`")
		if(NOT _got STREQUAL _want)
			message(SEND_ERROR "self-test ${what}: read as ${_got}${_x_why}, expected ${_want}")
		else()
			message(STATUS "self-test ${what}: ${_got}${_x_why}")
		endif()
	endfunction()
	rt_expect("core after a result, Release" "n x = 0. ${_ucore}"
		"%1: x = 0\n${_core}\n\n" TRUE 2 "${_core}")
	rt_expect("core after a result, Devel" "n x = 0. ${_ucore}"
		"tree: normalize_cmd\n\tnormalize_sym\n\tspec\n\n${_tree}result tree: wff\n\tbf_eq :untyped\n\n%1: x = 0\ntree: unrealizable_core_cmd\n\tunrealizable_core_sym\n\n${_core}\n\n"
		TRUE 2 "${_core}")
	rt_expect("core alone" "${_ucore}" "${_core}\n\n" TRUE 1 "${_core}")
	rt_expect("continuation, Release" "x = 0. y = 0"
		"%1: x = 0\nleft over\n%2: y = 0\n\n" FALSE 2 "y = 0")
	rt_expect("continuation, Devel" "x = 0. y = 0"
		"${_tree}%1: x = 0\nleft over\n${_tree}%2: y = 0\n\n" FALSE 2 "y = 0")
	rt_expect("continuation before a core" "x = 0. y = 0. ${_ucore}"
		"%1: x = 0\nleft over\n%2: y = 0\n${_core}\n\n" FALSE 3 "${_core}")
	return()
endif()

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
	if(NOT _row MATCHES "^([^\t]+)\t([wb])\t([^\t]*)\t([^\t]+)(\t([^\t]*)(\t([^\t]+))?)?$")
		message(SEND_ERROR "line ${_index}: malformed: ${_row}")
		math(EXPR _failed "${_failed} + 1")
		continue()
	endif()
	set(_expect "${CMAKE_MATCH_1}")
	set(_kind "${CMAKE_MATCH_2}")
	set(_setup "${CMAKE_MATCH_3}")
	set(_fm "${CMAKE_MATCH_4}")
	set(_functions "${CMAKE_MATCH_8}")
	set(_paths "echo n dnf")
	if(CMAKE_MATCH_6)
		set(_paths "${CMAKE_MATCH_6}")
	endif()
	set(_pre "")
	if(NOT _setup STREQUAL "")
		set(_pre "${_setup} ")
	endif()
	math(EXPR _checked "${_checked} + 1")
	set(_seen "")   # symptoms observed, ` path:symptom` each
	set(_notes "")  # what was printed, for the report

	# the answer of `sat F`; `none` when it gives no verdict, which `sat P`
	# must then not give either
	set(_satF "")
	if(_kind STREQUAL "w" AND NOT _paths STREQUAL "display")
		rt_decide(_s "${_pre}" sat "${_functions}" "${_fm}")
		set(_satF "none")
		if(_s_ok AND _s_n EQUAL 1)
			set(_satF "${_s_1}")
		endif()
	endif()

	separate_arguments(_plist UNIX_COMMAND "${_paths}")
	foreach(_path IN LISTS _plist)
		if(_path STREQUAL "display")
			set(_answers "")
			foreach(_flags "" "-c" "-H" "-c -H")
				rt_run(_r "${_flags}" "${_pre}${_fm}")
				set(_a "ok=${_r_ok}")
				if(_r_n GREATER 0)
					foreach(_k RANGE 1 ${_r_n})
						string(APPEND _a " `${_r_${_k}}`")
					endforeach()
				endif()
				if(_answers STREQUAL "")
					# the plain run must answer: four identical failures
					# are no round trip
					if(NOT _r_ok OR _r_n LESS 1)
						string(APPEND _seen " display:input")
						string(APPEND _notes "\n  display: does not answer:${_r_why}")
						break()
					endif()
					set(_answers "${_a}")
					set(_plain "${_a}")
				elseif(NOT _a STREQUAL _plain)
					string(APPEND _seen " display:differs")
					string(APPEND _notes "\n  display: with ${_flags}: ${_a}; plain: ${_plain}")
					break()
				endif()
			endforeach()
			continue()
		endif()

		rt_cmd(_c "${_path}" "${_fm}")
		rt_run(_r "" "${_pre}${_c}")
		if(NOT _r_ok OR _r_n LESS 1)
			string(APPEND _seen " ${_path}:input")
			string(APPEND _notes "\n  ${_path}: `${_c}` does not answer:${_r_why}")
			continue()
		endif()
		set(_P "${_r_${_r_n}}")
		string(APPEND _notes "\n  ${_path}: `${_P}`")
		# the stored result, with every type
		rt_run(_t "--print-types true" "${_pre}${_c}")
		set(_RT "")
		if(NOT _t_ok OR NOT _t_n EQUAL _r_n)
			string(APPEND _seen " ${_path}:typed")
			string(APPEND _notes " (with --print-types it does not answer:${_t_why})")
		else()
			set(_RT "${_t_${_t_n}}")
		endif()

		# determinism: a second fresh tau, and after unrelated commands
		set(_same TRUE)
		foreach(_which fresh after)
			set(_run "${_pre}")
			if(_which STREQUAL "after")
				set(_other "${_rt_unrelated}")
				# their sum has one bit more under `overflow off`
				if(_pre MATCHES "overflow off")
					string(REPLACE "= c:bv[2]" "= c:bv[3]" _other "${_other}")
				endif()
				set(_run "${_pre}${_other} ")
			endif()
			rt_run(_d "" "${_run}${_c}")
			if(NOT _d_ok OR _d_n LESS 1)
				set(_same FALSE)
			elseif(NOT _d_${_d_n} STREQUAL _P)
				set(_same FALSE)
				string(APPEND _notes " (${_which} run: `${_d_${_d_n}}`)")
			endif()
		endforeach()
		if(NOT _same)
			string(APPEND _seen " ${_path}:session")
		endif()

		# P read alone
		rt_run(_b "" "${_pre}${_P}")
		if(NOT _b_ok OR NOT _b_n EQUAL 1)
			string(APPEND _seen " ${_path}:unread")
			string(APPEND _notes " does not read back:${_b_why}")
			continue()
		endif()
		if(NOT _b_1 STREQUAL _P)
			string(APPEND _seen " ${_path}:reprint")
			string(APPEND _notes " reprints as `${_b_1}`")
		endif()
		rt_run(_bt "--print-types true" "${_pre}${_P}")
		if(NOT _bt_ok OR NOT _bt_n EQUAL 1)
			string(APPEND _seen " ${_path}:typed")
			string(APPEND _notes " read alone with --print-types it does not answer:${_bt_why}")
			set(_bt_1 "")
		endif()
		rt_canon(_x "${_bt_1}")
		rt_canon(_y "${_RT}")
		if(NOT _x STREQUAL _y AND NOT _RT STREQUAL "" AND NOT _bt_1 STREQUAL "")
			string(APPEND _seen " ${_path}:tree")
			string(APPEND _notes " reads back as `${_bt_1}`, the result is `${_RT}`")
		endif()

		# a core is unrealizable; read back, it must still be
		if(_path MATCHES "^(explain|core)$")
			rt_run(_v "" "${_pre}realizable ${_P}")
			if(NOT _v_ok OR NOT _v_n EQUAL 1 OR NOT _v_1 STREQUAL "F")
				string(APPEND _seen " ${_path}:core")
				string(APPEND _notes " realizable `${_v_1}`${_v_why}")
			endif()
		endif()
		if(_path MATCHES "^(echo|n|dnf|qelim)$")
			if(_kind STREQUAL "w")
				rt_decide(_v "${_pre}" valid "${_functions}" "(${_P}) <-> (${_fm})")
				if(NOT _v_ok)
					rt_decide(_v "${_pre}" valid "${_functions}" "G((${_P}) <-> (${_fm}))")
				endif()
			else()
				rt_decide(_v "${_pre}" valid "${_functions}" "(${_P}) = (${_fm})")
			endif()
			if(NOT _v_ok OR NOT _v_n EQUAL 1 OR NOT _v_1 STREQUAL "T")
				string(APPEND _seen " ${_path}:equiv")
				string(APPEND _notes " not equivalent (${_v_1}${_v_why})")
			endif()
			# sat of the text answers as sat of the formula: the same
			# verdict, or none for both
			if(_kind STREQUAL "w" AND NOT _satF STREQUAL "")
				rt_decide(_q "${_pre}" sat "${_functions}" "${_P}")
				set(_satP "none")
				if(_q_ok AND _q_n EQUAL 1)
					set(_satP "${_q_1}")
				endif()
				if(NOT _satP STREQUAL _satF)
					string(APPEND _seen " ${_path}:sat")
					string(APPEND _notes " sat `${_satP}`, of the formula `${_satF}`")
				endif()
			endif()
		endif()
	endforeach()

	# compare the observed symptoms with the marks
	set(_want "")
	if(_expect MATCHES "^known ")
		string(REGEX MATCHALL "[a-z]+:[a-z]+" _marks "${_expect}")
		foreach(_m IN LISTS _marks)
			string(APPEND _want " ${_m}")
		endforeach()
	elseif(NOT _expect STREQUAL "ok")
		message(SEND_ERROR "line ${_index}: expectation `${_expect}` is neither ok nor known")
	endif()
	# as sets: the order of the marks is free (symptoms hold no brackets,
	# so list commands are safe here)
	foreach(_v _want _seen)
		string(STRIP "${${_v}}" _l)
		string(REPLACE " " ";" _l "${_l}")
		list(SORT _l)
		list(REMOVE_DUPLICATES _l)
		string(REPLACE ";" " " ${_v} "${_l}")
	endforeach()
	if(RECORD)
		message(STATUS "line ${_index}\t${_seen}\t${_fm}${_notes}")
	elseif(NOT _seen STREQUAL _want)
		message(SEND_ERROR "line ${_index}: `${_fm}`: marked `${_want}`, observed `${_seen}`${_notes}")
		math(EXPR _failed "${_failed} + 1")
	elseif(NOT _expect STREQUAL "ok")
		message(STATUS "line ${_index}: `${_fm}`: ${_expect}, as marked")
	endif()
endwhile()

message(STATUS "print round trip: ${_checked} formulas checked, ${_failed} failed")
if(_failed GREATER 0)
	message(FATAL_ERROR "print round trip: ${_failed} of ${_checked} failed")
endif()
