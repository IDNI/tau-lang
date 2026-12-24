# `tau compile` against `tau <spec.tau>`, over the same input: the program of a
# spec and the interpreter ask for the same inputs, print the same outputs in
# the same order at the same steps and the same errors, write the same file and
# end with the same exit code, and the program prints each line of EXPECT.
# Usage: cmake -DTAU=<tau> -DSPEC=<specification> -DTMP=<scratch>
#               -DEXE_SUFFIX=<.exe|> [-DINPUT=<line~line...>] [-DEXPECT=<line~line...>]
#               [-DDATA=<line~line...>] [-DKIND=TABLE|SOLVING] [-DERROR=<text>]
#               [-DSAYS=<text>] -P check_compile_same.cmake
# INPUT holds the values the console streams read, in the order run asks for
# them; a spec without inputs runs three steps. DATA is the content of the file
# data.in, which the spec may read; what it writes to data.out is compared.
# KIND is the program expected: the table of a machine, or one that solves each
# step. ERROR is a part of the error that ends the run; without it the run ends
# with 0. SAYS is a part of what the program says beside its outputs, a warning
# or why it asks for a value again. A `~` parts the lines, since CMake's `;` and an interval's bracket both
# mean something in a list.
if(NOT TAU OR NOT SPEC OR NOT TMP)
	message(FATAL_ERROR "usage: -DTAU=<tau> -DSPEC=<specification> "
		"-DTMP=<scratch> -DEXE_SUFFIX=<.exe|> -P check_compile_same.cmake")
endif()

file(REMOVE_RECURSE "${TMP}")
file(MAKE_DIRECTORY "${TMP}")
file(WRITE "${TMP}/spec.tau" "${SPEC}\n")
set(_exe "${TMP}/spec_exe${EXE_SUFFIX}")
# the empty line ends the input; without one, two of them go on and q stops
if(DEFINED INPUT AND NOT INPUT STREQUAL "")
	string(REPLACE "~" "\n" _input "${INPUT}")
	file(WRITE "${TMP}/in" "${_input}\n\n")
else()
	file(WRITE "${TMP}/in" "\n\nq\n")
endif()
if(DEFINED DATA AND NOT DATA STREQUAL "")
	string(REPLACE "~" "\n" _data "${DATA}")
	file(WRITE "${TMP}/data.in" "${_data}\n")
endif()

execute_process(COMMAND "${TAU}" compile "${TMP}/spec.tau" -o "${_exe}"
	RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
if(NOT _rc STREQUAL "0" OR NOT EXISTS "${_exe}")
	message("${_out}${_err}")
	message(FATAL_ERROR "FAIL: tau compile exited ${_rc}")
endif()
if(DEFINED KIND AND NOT KIND STREQUAL "")
	set(_call_TABLE "program::run_table(")
	set(_call_SOLVING "program::run_spec(")
	file(READ "${TMP}/spec.tau.build/main.cpp" _main)
	string(FIND "${_main}" "${_call_${KIND}}" _at)
	if(NOT DEFINED _call_${KIND} OR _at EQUAL -1)
		message("${_out}${_err}")
		message(FATAL_ERROR "FAIL: the program is not of the kind ${KIND}")
	endif()
endif()

# The parts of a text that match, one per line; brackets are written < and >,
# since a bracket keeps a CMake list from being taken apart.
function(matches_of raw regex out_var)
	string(ASCII 27 _esc)
	string(REGEX REPLACE "${_esc}\\[[0-9;]*m" "" _text "\n${raw}")
	string(REPLACE "\r" "" _text "${_text}")
	string(REPLACE ";" "<semicolon>" _text "${_text}")
	string(REPLACE "[" "<" _text "${_text}")
	string(REPLACE "]" ">" _text "${_text}")
	string(REGEX MATCHALL "${regex}" _lines "${_text}")
	list(JOIN _lines "\n" _lines)
	set(${out_var} "${_lines}\n" PARENT_SCOPE)
endfunction()
# the line that starts a step, and every line that gives a name a value: a
# prompt, an output after it, one that should not be shown at all, and the
# value chosen for an uninterpreted constant
set(_step_lines "Execution step: [0-9]+|[^\n]* :=[^\n]*")
# an output, which may stand after a prompt on its line
set(_outputs "[ou][A-Za-z0-9_.]*<[0-9]+> +:= [^\n]*")

# Runs a program over the input; sets _<who>_rc, _<who>_err, _<who> (its step
# lines) and _<who>_file (what it wrote to data.out).
macro(run_over_input who)
	file(REMOVE "${TMP}/data.out")
	execute_process(COMMAND ${ARGN} INPUT_FILE "${TMP}/in"
		WORKING_DIRECTORY "${TMP}" RESULT_VARIABLE _${who}_rc
		OUTPUT_VARIABLE _${who}_out ERROR_VARIABLE _${who}_err TIMEOUT 120)
	matches_of("${_${who}_out}" "${_step_lines}" _${who})
	set(_${who}_file "")
	if(EXISTS "${TMP}/data.out")
		file(READ "${TMP}/data.out" _${who}_file)
	endif()
endmacro()
run_over_input(program "${_exe}")
# a program prints its timings only when asked
run_over_input(run "${TAU}" --benchmarks false "${TMP}/spec.tau")

# a result that is no number is a timeout or a signal
if(NOT _program STREQUAL _run OR NOT _program_rc STREQUAL _run_rc
		OR NOT _program_file STREQUAL _run_file
		OR NOT _program_err STREQUAL _run_err
		OR NOT _program_rc MATCHES "^[0-9]+$")
	message("program (exit ${_program_rc}):\n${_program}${_program_file}${_program_err}")
	message("run (exit ${_run_rc}):\n${_run}${_run_file}${_run_err}")
	message(FATAL_ERROR "FAIL: the program and run differ")
endif()
if(DEFINED ERROR AND NOT ERROR STREQUAL "")
	string(FIND "${_program_err}" "${ERROR}" _at)
	if(_at EQUAL -1 OR _program_rc STREQUAL "0")
		message("program (exit ${_program_rc}):\n${_program}${_program_err}")
		message(FATAL_ERROR "FAIL: the program does not end with: ${ERROR}")
	endif()
elseif(NOT _program_rc STREQUAL "0"
		OR NOT "${_program}${_program_file}" MATCHES ":=")
	message("program (exit ${_program_rc}):\n${_program}${_program_err}")
	message(FATAL_ERROR "FAIL: the program fails or prints no output")
endif()
if(DEFINED SAYS AND NOT SAYS STREQUAL "")
	string(FIND "${_program_err}" "${SAYS}" _at)
	if(_at EQUAL -1)
		message("program (exit ${_program_rc}):\n${_program}${_program_err}")
		message(FATAL_ERROR "FAIL: the program does not say: ${SAYS}")
	endif()
endif()
if(DEFINED EXPECT AND NOT EXPECT STREQUAL "")
	matches_of("${_program_out}" "${_outputs}" _program_outputs)
	string(REPLACE "~" ";" _expect "${EXPECT}")
	string(REPLACE "[" "<" _expect "${_expect}")
	string(REPLACE "]" ">" _expect "${_expect}")
	foreach(_line IN LISTS _expect)
		if(NOT _line MATCHES "^${_outputs}$")
			message(FATAL_ERROR "FAIL: EXPECT holds no output: ${_line}")
		endif()
		string(FIND "\n${_program_outputs}" "\n${_line}\n" _at)
		if(_at EQUAL -1)
			message("program:\n${_program_outputs}")
			message(FATAL_ERROR "FAIL: no output ${_line}")
		endif()
	endforeach()
endif()
message("SAME: ${_program}${_program_file}")
file(REMOVE_RECURSE "${TMP}")
