# Asks Tau the questions of tests/repl/regressions/*.txt, one for each fault
# that was found, and compares what it answers with the right answer.
#
#   cmake -DTAU=<tau> -P tests/repl/check_regressions.cmake
#
# asks all of them of any program and ends with how many it gets right. Its
# exit status is 0 when no closed fault is back. Options, before -P:
#
#   -DCASE=<name>       only this one
#   -DONLY=<regex>      only the names that match
#   -DCORPUS=<file>     only the questions of this file
#   -DSECONDS=<n>       how long one question may take (60), 0 for no limit
#   -DSLOW=ON           the slow ones too (CASE and ONLY always ask them)
#   -DVERBOSE=ON        prints what Tau printed for the wrong ones
#
# The ctest cases test_repl-regression-<name> run it with one CASE each.
#
# A question is a block of a corpus file. Its name stands alone at the start of
# a line and says what went wrong, the comment above it says why the answer is
# right, and the lines below begin with a tab:
#
#	right <what must hold>   several lines: all of them
#	flags <options of tau>
#	unplayed                 the answer alone is asked: tau does not play the
#	                         program to check a verdict (TAU_LTL_SELF_CHECK_STEPS)
#	input i2 1 1 0           writes the file i2, one value a line, for a stream
#	                         `i2 : bv[1] := in file("i2")`: a file has a line
#	                         for each step, read or not, and needs no order
#	needs ltlsynt            is answered with Spot's program only
#	open                     still wrong today, see below
#	slow                     takes more than a few seconds
#	> <a line typed at the prompt>
#
# What must hold is one of
#
#	T, F             the answer to the last question
#	refused          no verdict, and a message that says why
#	ends             it ends, and without an error
#	o1 x 1 0         a run gives o1 the value 1 at step 1 and 0 at step 2; x
#	                 says nothing of a step
#	text <regex>     the output matches this regular expression of CMake, where
#	                 \n is the end of a line and `.` any character, that one too.
#	                 The greeting and the lines typed at the prompt are no
#	                 output
#	no <regex>       the output does not match. No question has such lines
#	                 alone: a program that prints nothing would meet them
#
# The program must end by itself with exit status 0 in every case.
#
# An `open` question is a known fault. Its case passes while the answer is
# wrong and fails as soon as it is right, so that nobody overlooks the cure:
# then take the word `open` out, and the question guards the repair.

cmake_minimum_required(VERSION 3.22.1)

if(NOT TAU AND NOT SELFTEST)
	message(FATAL_ERROR "usage: cmake -DTAU=<tau> [-DCASE=<name>] "
		"-P check_regressions.cmake")
endif()
if(TAU)
	get_filename_component(TAU "${TAU}" ABSOLUTE)
endif()
if(NOT DEFINED SECONDS)
	set(SECONDS 60)
endif()
if(CORPUS)
	get_filename_component(_files "${CORPUS}" ABSOLUTE)
else()
	file(GLOB _files "${CMAKE_CURRENT_LIST_DIR}/regressions/*.txt")
endif()

string(ASCII 27 _esc)

# cut_line(<text> <line>): moves the first line of the variable <text> to
# <line>. No list command here or below: they do not leave `;` and brackets
# alone, and a formula has both.
macro(cut_line text line)
	string(FIND "${${text}}" "\n" _eol)
	if(_eol EQUAL -1)
		set(${line} "${${text}}")
		set(${text} "")
	else()
		string(SUBSTRING "${${text}}" 0 ${_eol} ${line})
		math(EXPR _eol "${_eol} + 1")
		string(SUBSTRING "${${text}}" ${_eol} -1 ${text})
	endif()
endmacro()

# played(<out> <output> <stream> <step>): the value the run printed for the
# stream at the step, without braces and type, 1 for T and 0 for F; empty when
# it printed none. The member of a tuple, as in `s.b0`, is printed on a line of
# its own or in that of its stream, `s[1] := { b0: "1", b1: "0" }`.
function(played out output stream step)
	set(${out} "" PARENT_SCOPE)
	set(_member "")
	string(FIND "${output}" "\n${stream}[${step}]" _at)
	if(_at EQUAL -1 AND stream MATCHES "^(.+)[.]([^.]+)$")
		set(_member "${CMAKE_MATCH_2}")
		string(FIND "${output}" "\n${CMAKE_MATCH_1}[${step}]" _at)
	endif()
	if(_at EQUAL -1)
		return()
	endif()
	math(EXPR _at "${_at} + 1")
	string(SUBSTRING "${output}" ${_at} -1 _rest)
	cut_line(_rest _line)
	string(FIND "${_line}" ":= " _at)
	if(_at EQUAL -1)
		return()
	endif()
	math(EXPR _at "${_at} + 3")
	string(SUBSTRING "${_line}" ${_at} -1 _value)
	string(STRIP "${_value}" _value)
	if(NOT _member STREQUAL "")
		if(NOT _value MATCHES "[{,] *${_member}: \"([^\"]*)\"")
			return()
		endif()
		set(_value "${CMAKE_MATCH_1}")
	endif()
	if(_value MATCHES "^{ *([^{}]*[^{} ]) *}(:[^ ]+)?$")
		set(_value "${CMAKE_MATCH_1}")
	endif()
	if(_value STREQUAL "T")
		set(_value 1)
	elseif(_value STREQUAL "F")
		set(_value 0)
	endif()
	set(${out} "${_value}" PARENT_SCOPE)
endfunction()

# last_answer(<out> <output>): the text of the line `%<number>: <text>` that
# answers the last question, empty when there is none. Read from the end: a
# pattern that begins with `.*` takes minutes on a long output without such a
# line.
function(last_answer out output)
	set(${out} "" PARENT_SCOPE)
	while(TRUE)
		string(FIND "${output}" "\n%" _at REVERSE)
		if(_at EQUAL -1)
			return()
		endif()
		string(SUBSTRING "${output}" ${_at} -1 _rest)
		if(_rest MATCHES "^\n%[0-9]+: ([^\n]*)")
			set(_last "${CMAKE_MATCH_1}")
			# more prompts than the one of `q` behind it: it answers an
			# earlier question, and the last one has no answer
			if(NOT _rest MATCHES "tau> .*tau> ")
				set(${out} "${_last}" PARENT_SCOPE)
			endif()
			return()
		endif()
		string(SUBSTRING "${output}" 0 ${_at} output)
	endwhile()
endfunction()

# wrong(<out> <what must hold> <output> <error>): what is wrong with the
# output, or nothing. <error> is the first line that reports an error, <said>
# what stood on standard error.
function(wrong out right output _error said)
	set(_why "")
	last_answer(_last "${output}")
	if(right STREQUAL "T" OR right STREQUAL "F")
		if(_error)
			set(_why "`${_error}`")
		elseif(_last STREQUAL "")
			set(_why "no answer")
		elseif(NOT _last STREQUAL right)
			set(_why "the answer is ${_last}")
		endif()
	elseif(right STREQUAL "refused")
		if(output MATCHES "\n%[0-9]+: ([TF])[ \n]")
			set(_why "the answer is ${CMAKE_MATCH_1}")
		elseif(said STREQUAL "")
			set(_why "nothing says why there is no answer")
		endif()
	elseif(right STREQUAL "ends")
		if(_error)
			set(_why "`${_error}`")
		endif()
	elseif(right MATCHES "^(text|no) (.*)$")
		set(_kind "${CMAKE_MATCH_1}")
		string(REPLACE "\\n" "\n" _regex "${CMAKE_MATCH_2}")
		# the greeting has a T and an F in it, and says nothing of the question
		string(FIND "${output}" "\"help command\".\n" _at)
		if(NOT _at EQUAL -1)
			string(SUBSTRING "${output}" ${_at} -1 output)
		endif()
		string(REGEX REPLACE "(\n(\\[ %[0-9]+ \\] )?tau> )[^\n]*" "\\1"
			_printed "${output}")
		if(NOT _printed MATCHES "${_regex}")
			if(_kind STREQUAL "text")
				set(_why "the text is missing")
			endif()
		elseif(_kind STREQUAL "no")
			set(_why "it prints `${CMAKE_MATCH_0}`")
		endif()
	elseif(right MATCHES "^([A-Za-z_][A-Za-z0-9_.]*) (.*)$")
		set(_stream "${CMAKE_MATCH_1}")
		string(REPLACE " " ";" _values "${CMAKE_MATCH_2}")
		set(_step 0)
		foreach(_want ${_values})
			played(_got "${output}" "${_stream}" ${_step})
			if(NOT _want STREQUAL "x")
				if(_got STREQUAL "")
					string(APPEND _why " no ${_stream}[${_step}]")
				elseif(NOT _got STREQUAL _want)
					string(APPEND _why " ${_stream}[${_step}] is ${_got}")
				endif()
			endif()
			math(EXPR _step "${_step} + 1")
		endforeach()
		string(STRIP "${_why}" _why)
		if(_error AND NOT _why)
			set(_why "`${_error}`")
		endif()
	else()
		message(FATAL_ERROR "unknown expectation `${right}`")
	endif()
	set(${out} "${_why}" PARENT_SCOPE)
endfunction()

# ask(<name> <block>): types the question and reports. Sets
# _result to right, wrong, still open or cured.
function(ask name block)
	if(NOT "\n${block}" MATCHES "\n\tright (n[^o]|no[^ ]|[^n])")
		message(FATAL_ERROR "${name}: nothing says what has to be printed")
	endif()
	set(_dir "${CMAKE_CURRENT_BINARY_DIR}/regression-${name}")
	file(MAKE_DIRECTORY "${_dir}")
	set(_flags "")
	set(_env "")
	set(_typed "")
	set(_open FALSE)
	set(_rest "${block}")
	while(NOT _rest STREQUAL "")
		cut_line(_rest _line)
		if(_line MATCHES "^\t> ?(.*)$")
			string(APPEND _typed "${CMAKE_MATCH_1}\n")
		elseif(_line STREQUAL "\topen")
			set(_open TRUE)
		elseif(_line STREQUAL "\tunplayed")
			set(_env "${CMAKE_COMMAND}" -E env TAU_LTL_SELF_CHECK_STEPS=0)
		elseif(_line MATCHES "^\tflags (.*)$")
			separate_arguments(_flags UNIX_COMMAND "${CMAKE_MATCH_1}")
		elseif(_line MATCHES "^\tinput ([A-Za-z0-9_]+) (.*)$")
			set(_input "${CMAKE_MATCH_1}")
			string(REPLACE " " "\n" _rows "${CMAKE_MATCH_2}")
			file(WRITE "${_dir}/${_input}" "${_rows}\n")
		elseif(NOT _line MATCHES "^(\tright .*|\tneeds ltlsynt|\tslow|)$")
			message(FATAL_ERROR "${name}: cannot read `${_line}`")
		endif()
	endwhile()
	file(WRITE "${_dir}/typed" "${_typed}q\n")
	set(_limit "")
	if(SECONDS GREATER 0)
		set(_limit TIMEOUT ${SECONDS})
	endif()
	execute_process(COMMAND ${_env} "${TAU}" --benchmarks false ${_flags} -X
		INPUT_FILE "${_dir}/typed" WORKING_DIRECTORY "${_dir}" ${_limit}
		OUTPUT_VARIABLE _out ERROR_VARIABLE _err RESULT_VARIABLE _status)
	# a program that cannot be started is no answer, right or wrong, and no
	# reason to call an open question still open
	if(_status MATCHES "^12[67]$|^No such file|[Pp]ermission denied")
		message(FATAL_ERROR "cannot start ${TAU}: ${_status}\n${_err}")
	endif()
	file(REMOVE_RECURSE "${_dir}")
	set(_out "\n${_out}\n${_err}\n")
	# as in add_repl_test.cmake: a report prints red and need not hold the word
	if(_out MATCHES "\n([^\n]*(Error|terminate called|Assertion|${_esc}\\[31m)[^\n]*)")
		set(_error "${CMAKE_MATCH_1}")
	else()
		set(_error "")
	endif()
	string(REGEX REPLACE "${_esc}\\[[0-9;]*[A-Za-z]" "" _out "${_out}")
	string(REGEX REPLACE "${_esc}\\[[0-9;]*[A-Za-z]" "" _error "${_error}")
	set(_why "")
	set(_sep "")
	if(NOT _status STREQUAL "0")
		set(_why "it ended with `${_status}`")
		set(_sep "; ")
	endif()
	set(_rest "${block}")
	while(NOT _rest STREQUAL "")
		cut_line(_rest _line)
		if(_line MATCHES "^\tright (.*)$")
			set(_right "${CMAKE_MATCH_1}")
			wrong(_one "${_right}" "${_out}" "${_error}" "${_err}")
			if(_one)
				string(APPEND _why "${_sep}${_one} (right: ${_right})")
				set(_sep "; ")
			endif()
		endif()
	endwhile()
	if(_open)
		if(_why)
			set(_result "open")
			message(STATUS "still open  ${name}: ${_why}")
		else()
			set(_result "cured")
			message(STATUS "CURED       ${name}: the answer is right now, "
				"take the word `open` out of its question")
		endif()
	elseif(_why)
		set(_result "wrong")
		message(STATUS "WRONG       ${name}: ${_why}")
	else()
		set(_result "right")
		if(CASE OR VERBOSE)
			message(STATUS "right       ${name}")
		endif()
	endif()
	if(_why AND (VERBOSE OR CASE) AND NOT _open)
		message(STATUS "typed:\n${_typed}printed:${_out}")
	endif()
	set(_result "${_result}" PARENT_SCOPE)
endfunction()

# cmake -DSELFTEST=1 -P this: what the functions above say of outputs written
# here, `right` or what they find wrong.
function(selftest_case expected right output)
	set(_error "")
	if(ARGC GREATER 3)
		set(_error "${ARGV3}")
	endif()
	wrong(_why "${right}" "\n${output}\n" "${_error}" "${_error}")
	if(_why STREQUAL "")
		set(_why "right")
	endif()
	if(NOT _why STREQUAL expected)
		message(FATAL_ERROR "`${right}` of `${output}`: `${_why}`, not `${expected}`")
	endif()
endfunction()

# A corpus with the one question <block> is refused with <expected>, before any
# program is started.
function(selftest_refused expected block)
	set(_corpus "${CMAKE_CURRENT_BINARY_DIR}/refused_question.txt")
	file(WRITE "${_corpus}" "refused_question\n${block}")
	execute_process(COMMAND "${CMAKE_COMMAND}" "-DTAU=${CMAKE_COMMAND}"
			"-DCORPUS=${_corpus}" -P "${CMAKE_CURRENT_LIST_FILE}"
		OUTPUT_QUIET ERROR_VARIABLE _said RESULT_VARIABLE _status)
	file(REMOVE_RECURSE "${_corpus}"
		"${CMAKE_CURRENT_BINARY_DIR}/regression-refused_question")
	string(REGEX REPLACE "[ \n]+" " " _said "${_said}")
	string(FIND "${_said}" "refused_question: ${expected}" _at)
	if(_status EQUAL 0 OR _at EQUAL -1)
		message(FATAL_ERROR "`${block}` is not refused with `${expected}`: ${_said}")
	endif()
endfunction()

if(SELFTEST)
	set(_silent "nothing says what has to be printed")
	selftest_refused("${_silent}" "\t> sat x = 0\n")
	selftest_refused("${_silent}" "\tright no F\n\t> sat x = 0\n")
	selftest_refused("${_silent}" "\tT\n\t> sat x = 0\n")
	selftest_refused("cannot read `\to1 1 0`" "\tright T\n\to1 1 0\n\t> sat x = 0\n")
	selftest_case("right" "T" "%1: T")
	selftest_case("right" "F" "%1: T\n%2: F")
	selftest_case("the answer is F" "T" "%1: T\n%2: F")
	selftest_case("no answer" "T" "Quit.")
	selftest_case("right" "T" "%1: T\n%-: this is no answer")
	selftest_case("right" "T" "%1: T\n\n[ %1 ] tau> q\nQuit.")
	selftest_case("no answer" "T" "%1: T\n\n[ %1 ] tau> sat x\n\n[ %1 ] tau> q")
	selftest_case("the answer is o1[0] = 1" "T" "%1: T\n%12: o1[0] = 1\nQuit.")
	selftest_case("`(Error) x`" "T" "%1: T" "(Error) x")
	selftest_case("right" "refused" "Quit." "x is a free variable")
	selftest_case("the answer is T" "refused" "%1: T" "x is a free variable")
	selftest_case("nothing says why there is no answer" "refused" "Quit.")
	selftest_case("right" "ends" "%1: x = 0")
	selftest_case("right" "text a.*b" "a\nb")
	selftest_case("right" "text a\\nb" "a\nb")
	selftest_case("the text is missing" "text c" "a\nb")
	selftest_case("it prints `a\nb`" "no a.*b" "a\nb")
	selftest_case("the text is missing" "text x = 0" "tau> n x = 0\n%1: T")
	selftest_case("the text is missing" "text x = 0" "[ %1 ] tau> n x = 0\n%2: T")
	selftest_case("right" "no x = 0" "[ %1 ] tau> n x = 0\n%2: T")
	selftest_case("right" "text %2: x = 0" "[ %1 ] tau> n x = 0\n%2: x = 0")
	set(_greeting "Welcome to the Tau Language Framework version 1 by IDNI AG.\n\nFor built-in help, type \"help\" or \"help command\".\n\n")
	selftest_case("the text is missing" "text T" "${_greeting}tau> q\nQuit.")
	selftest_case("right" "text T" "${_greeting}tau> sat x = 0\n%1: T")
	set(_run "o1[0] := 1\no2[0] := x'\nu[0]  := F\no1[1] := { 200 }:bv[8]\no1[10] := 7")
	selftest_case("right" "o1 1 200" "${_run}")
	selftest_case("right" "o1 x 200" "${_run}")
	selftest_case("right" "o2 x'" "${_run}")
	selftest_case("right" "u 0" "${_run}")
	selftest_case("o1[1] is 200" "o1 1 20" "${_run}")
	selftest_case("no o2[1]" "o2 x' 1" "${_run}")
	message(STATUS "the checker tells right from wrong")
	return()
endif()

foreach(_result right wrong open cured skipped)
	set(_n_${_result} 0)
endforeach()
set(_names " ")
foreach(_file ${_files})
	file(READ "${_file}" _text)
	string(REPLACE "\r" "" _text "${_text}")
	if(CASE)
		# straight to the block
		string(FIND "\n${_text}" "\n${CASE}\n" _at)
		if(_at EQUAL -1)
			continue()
		endif()
		string(SUBSTRING "${_text}" ${_at} -1 _text)
	endif()
	set(_text "${_text}\n\n")
	set(_name "")
	set(_block "")
	while(NOT _text STREQUAL "")
		cut_line(_text _line)
		if(_line MATCHES "^\t")
			string(APPEND _block "${_line}\n")
			continue()
		elseif(_line MATCHES "^#" OR (_line STREQUAL "" AND NOT _name))
			continue()
		endif()
		if(_name)
			if(NOT CASE AND NOT ONLY AND NOT SLOW AND _block MATCHES "(^|\n)\tslow\n")
				math(EXPR _n_skipped "${_n_skipped} + 1")
			elseif(NOT ONLY OR _name MATCHES "${ONLY}")
				ask("${_name}" "${_block}")
				math(EXPR _n_${_result} "${_n_${_result}} + 1")
			endif()
			if(CASE)
				break()
			endif()
		endif()
		set(_name "${_line}")
		set(_block "")
		if(_name AND NOT _name MATCHES "^[a-z0-9_]+$")
			message(FATAL_ERROR "${_file}: cannot read `${_name}`")
		endif()
		if(_name AND _names MATCHES " ${_name} ")
			message(FATAL_ERROR "${_file}: a second question has the name ${_name}")
		endif()
		string(APPEND _names "${_name} ")
	endwhile()
endforeach()

math(EXPR _closed "${_n_right} + ${_n_wrong}")
math(EXPR _known "${_n_open} + ${_n_cured}")
math(EXPR _all "${_closed} + ${_known}")
if(_all EQUAL 0)
	message(FATAL_ERROR "no such question")
endif()
if(NOT CASE)
	message(STATUS "${_n_right} of ${_closed} regression questions right, "
		"${_n_wrong} wrong; of ${_known} open faults ${_n_cured} cured"
		"; ${_n_skipped} slow ones not asked")
endif()
if(_n_wrong GREATER 0 OR _n_cured GREATER 0)
	message(FATAL_ERROR "not as the questions say")
endif()
