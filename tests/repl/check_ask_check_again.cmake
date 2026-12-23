# examples/ask_check_again, run by its host: the specification by `tau`, or
# with COMPILED the program `tau compile` makes of it. Either must print
# expected.txt, which follows from the comments of agent.tau and the stand-in
# model of host.py.
# Usage: cmake -DTAU=<tau> -DSPEC=<agent.tau> -DTMP=<scratch> -DPYTHON=<python3>
#               -DEXE_SUFFIX=<.exe|> [-DPRESET=<platform>] [-DSDK=<sdk-dir>]
#               [-DCOMPILED=ON] -P check_ask_check_again.cmake
if(NOT TAU OR NOT SPEC OR NOT TMP OR NOT PYTHON)
	message(FATAL_ERROR "usage: -DTAU=<tau> -DSPEC=<agent.tau> "
		"-DTMP=<scratch> -DPYTHON=<python3> -P check_ask_check_again.cmake")
endif()

get_filename_component(_example "${SPEC}" DIRECTORY)
file(REMOVE_RECURSE "${TMP}")
file(MAKE_DIRECTORY "${TMP}")
file(COPY_FILE "${SPEC}" "${TMP}/agent.tau")
if(COMPILED)
	set(_program "${TMP}/agent${EXE_SUFFIX}")
	set(_extra "")
	if(PRESET)
		list(APPEND _extra --preset "${PRESET}")
	endif()
	set(_command "${TAU}")
	if(SDK)
		set(_command "${CMAKE_COMMAND}" -E env "TAU_SDK_DIR=${SDK}" "${TAU}")
	endif()
	execute_process(COMMAND ${_command} compile "${TMP}/agent.tau"
			-o "${_program}" ${_extra}
		RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
	if(NOT _rc STREQUAL "0" OR NOT EXISTS "${_program}")
		message(FATAL_ERROR "tau compile exited ${_rc}\n${_out}${_err}")
	endif()
else()
	set(_program "${TAU}" --benchmarks false "${TMP}/agent.tau")
endif()

execute_process(COMMAND "${PYTHON}" "${_example}/host.py" ${_program}
	RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
file(READ "${_example}/expected.txt" _expected)
string(REPLACE "\r\n" "\n" _out "${_out}")
string(REPLACE "\r\n" "\n" _expected "${_expected}")
if(NOT _rc STREQUAL "0" OR NOT _out STREQUAL _expected)
	message(FATAL_ERROR "exit ${_rc}, expected\n${_expected}\nbut got\n"
		"${_out}\n${_err}")
endif()
message("AS EXPECTED")
