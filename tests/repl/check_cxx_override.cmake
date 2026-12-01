# `tau compile --cxx <name>` must hand the name through to the emitted
# project's configure instead of replacing it with the preset's compiler, and
# that configure must fail: CXX is a compiler that does not exist (the
# default), or one of another family than the SDK's, which TauConfig refuses.
# The configure log is printed for the caller's PASS regex. A CMake script so
# the case needs no shell, no mktemp and no grep.
# Usage: cmake -DTAU=<tau> -DSPEC=<spec> -DTMP=<scratch> [-DPRESET=<platform>]
#               [-DSDK=<sdk-dir>] [-DCXX=<compiler>] -P this.
if(NOT TAU OR NOT SPEC OR NOT TMP)
	message(FATAL_ERROR "usage: -DTAU=<tau> -DSPEC=<spec> -DTMP=<scratch>")
endif()
if(NOT CXX)
	set(CXX /nonexistent/c++)
endif()

file(REMOVE_RECURSE "${TMP}")
file(MAKE_DIRECTORY "${TMP}")
# The build tree is placed beside the spec file, so it gets a stable name.
set(_spec "${TMP}/spec.tau")
file(COPY_FILE "${SPEC}" "${_spec}")

set(_extra "")
if(PRESET)
	list(APPEND _extra --preset "${PRESET}")
endif()
set(_command "${TAU}")
if(SDK)
	# The preset's platform and the SDK must agree; the host SDK is passed for
	# the same reason add_compile_test passes it.
	set(_command "${CMAKE_COMMAND}" -E env "TAU_SDK_DIR=${SDK}" "${TAU}")
endif()
execute_process(COMMAND ${_command} compile --cxx "${CXX}" "${_spec}"
		-o "${TMP}/out" ${_extra}
	RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err TIMEOUT 600)
if(_rc STREQUAL "0")
	message(FATAL_ERROR "tau compile succeeded with --cxx ${CXX}")
endif()

# The configure log names the compiler the configure was told to use; the
# caller's PASS regex matches that name, so it must reach the output.
set(_log "${_spec}.build/configure.log")
if(EXISTS "${_log}")
	file(READ "${_log}" _log_text)
	message("${_log_text}")
else()
	set(_script_log "${_spec}.build/compile.log")
	set(_script_text "")
	if(EXISTS "${_script_log}")
		file(READ "${_script_log}" _script_text)
	endif()
	message(FATAL_ERROR "no configure log at ${_log}\n${_out}${_err}\n"
		"${_script_log}:\n${_script_text}")
endif()

file(REMOVE_RECURSE "${TMP}")
