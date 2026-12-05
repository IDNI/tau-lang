# `tau compile` against an SDK whose recorded compiler is not on this machine,
# as an installed SDK built elsewhere: the compile script takes another install
# of the same compiler from PATH (MODE=found), or, with none on PATH, fails
# and names --cxx (MODE=missing). The SDK is copied into the scratch directory
# with its tau-toolchain.txt pointing at a path that does not exist.
# Usage: cmake -DTAU=<tau> -DSPEC=<spec> -DTMP=<scratch> -DSDK=<sdk-dir>
#              -DMODE=found|missing -P this.
if(NOT TAU OR NOT SPEC OR NOT TMP OR NOT SDK OR NOT MODE MATCHES "^(found|missing)$")
	message(FATAL_ERROR "usage: -DTAU=<tau> -DSPEC=<spec> -DTMP=<scratch> "
		"-DSDK=<sdk-dir> -DMODE=found|missing")
endif()

file(REMOVE_RECURSE "${TMP}")
file(MAKE_DIRECTORY "${TMP}")
set(_spec "${TMP}/spec.tau")
file(COPY_FILE "${SPEC}" "${_spec}")
file(COPY "${SDK}/" DESTINATION "${TMP}/sdk")

include("${SDK}/tau-toolchain.txt")
get_filename_component(_cxx_name "${TAU_SDK_TOOLCHAIN_CXX}" NAME)
set(_command "${TAU}")
if(MODE STREQUAL "missing")
	# A name nothing has, and a PATH holding cmake alone, so no compiler of
	# the SDK's family is found either.
	set(_cxx_name "tau-no-such-c++")
	file(MAKE_DIRECTORY "${TMP}/bin")
	file(CREATE_LINK "${CMAKE_COMMAND}" "${TMP}/bin/cmake" SYMBOLIC)
	set(_command "${CMAKE_COMMAND}" -E env "PATH=${TMP}/bin" ${TAU})
endif()
file(WRITE "${TMP}/sdk/tau-toolchain.txt"
	"set(TAU_SDK_TOOLCHAIN_ID \"${TAU_SDK_TOOLCHAIN_ID}\")\n"
	"set(TAU_SDK_TOOLCHAIN_VERSION \"${TAU_SDK_TOOLCHAIN_VERSION}\")\n"
	"set(TAU_SDK_TOOLCHAIN_CXX \"${TMP}/no-such-dir/${_cxx_name}\")\n")

execute_process(COMMAND ${_command} compile --sdk-dir "${TMP}/sdk" "${_spec}"
		-o "${TMP}/out"
	RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err TIMEOUT 600)
set(_logs "")
foreach(_log compile.log configure.log)
	if(EXISTS "${_spec}.build/${_log}")
		file(READ "${_spec}.build/${_log}" _text)
		string(APPEND _logs "${_log}:\n${_text}\n")
	endif()
endforeach()
message("${_out}${_err}\n${_logs}")
if(MODE STREQUAL "found" AND NOT _rc STREQUAL "0")
	message(FATAL_ERROR "tau compile failed with the SDK's compiler moved")
endif()
if(MODE STREQUAL "missing" AND _rc STREQUAL "0")
	message(FATAL_ERROR "tau compile succeeded with no compiler of the SDK's family")
endif()

file(REMOVE_RECURSE "${TMP}")
