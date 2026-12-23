# `tau compile` against `tau <spec.tau>`, over the same input: the program of a
# spec and the interpreter print the same outputs, and each line of EXPECT.
# Usage: cmake -DTAU=<tau> -DSPEC=<specification> -DTMP=<scratch>
#               -DEXE_SUFFIX=<.exe|> [-DINPUT=<line~line...>] [-DEXPECT=<line~line...>]
#               -P check_compile_same.cmake
# INPUT holds the values the console streams read, in the order run asks for
# them; a spec without inputs runs three steps. A `~` parts the lines, since
# CMake's `;` and an interval's bracket both mean something in a list.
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

execute_process(COMMAND "${TAU}" compile "${TMP}/spec.tau" -o "${_exe}"
	RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
if(NOT _rc STREQUAL "0" OR NOT EXISTS "${_exe}")
	message("${_out}${_err}")
	message(FATAL_ERROR "FAIL: tau compile exited ${_rc}")
endif()

# The lines `name[t] := value` of an output stream, one per line.
function(outputs_of raw out_var)
	string(ASCII 27 _esc)
	string(REGEX REPLACE "${_esc}\\[[0-9;]*m" "" _text "\n${raw}")
	string(REPLACE "\r" "" _text "${_text}")
	string(REPLACE ";" "<semicolon>" _text "${_text}")
	string(REPLACE "[" "<" _text "${_text}")
	string(REPLACE "]" ">" _text "${_text}")
	# a prompt for an input may stand before an output on its line
	string(REGEX MATCHALL "[ou][A-Za-z0-9_.]*<[0-9]+> +:= [^\n]*" _lines "${_text}")
	list(JOIN _lines "\n" _lines)
	set(${out_var} "${_lines}\n" PARENT_SCOPE)
endfunction()

execute_process(COMMAND "${_exe}" INPUT_FILE "${TMP}/in"
	RESULT_VARIABLE _prc OUTPUT_VARIABLE _pout ERROR_VARIABLE _perr TIMEOUT 120)
execute_process(COMMAND "${TAU}" "${TMP}/spec.tau" INPUT_FILE "${TMP}/in"
	RESULT_VARIABLE _rrc OUTPUT_VARIABLE _rout ERROR_VARIABLE _rerr TIMEOUT 120)
outputs_of("${_pout}" _program)
outputs_of("${_rout}" _run)

if(NOT _program STREQUAL _run OR _program STREQUAL "\n" OR NOT _prc STREQUAL _rrc)
	message("program (exit ${_prc}):\n${_program}${_perr}")
	message("run (exit ${_rrc}):\n${_run}${_rerr}")
	message(FATAL_ERROR "FAIL: the program and run differ or print no output")
endif()
if(DEFINED EXPECT AND NOT EXPECT STREQUAL "")
	string(REPLACE "~" "\n" _expect "${EXPECT}")
	outputs_of("${_expect}" _expect)
	string(REPLACE "\n" ";" _expect "${_expect}")
	foreach(_line IN LISTS _expect)
		string(FIND "\n${_program}" "\n${_line}\n" _at)
		if(NOT _line STREQUAL "" AND _at EQUAL -1)
			message("program:\n${_program}")
			message(FATAL_ERROR "FAIL: no output ${_line}")
		endif()
	endforeach()
endif()
message("SAME: ${_program}")
file(REMOVE_RECURSE "${TMP}")
