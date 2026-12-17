# `tau compile` run from a directory with its SDK, or its compiler, named by a
# relative path. The nested configure runs in the build directory, so a path
# forwarded as given would resolve under that directory and fail for a valid
# SDK or compiler. MODE=sdk gives --sdk-dir relative to the working directory,
# MODE=env gives TAU_SDK_DIR relative, MODE=cxx gives --cxx relative (a link
# to the SDK's own compiler), and MODE=absolute is the control: the same SDK
# spelled absolute, which always built. Each prints COMPILED when the program
# was built.
# Usage: cmake -DTAU=<tau> -DSPEC=<spec> -DTMP=<scratch> -DSDK=<sdk-dir>
#              -DMODE=sdk|env|cxx|absolute -P this.
if(NOT TAU OR NOT SPEC OR NOT TMP OR NOT SDK
		OR NOT MODE MATCHES "^(sdk|env|cxx|absolute)$")
	message(FATAL_ERROR "usage: -DTAU=<tau> -DSPEC=<spec> -DTMP=<scratch> "
		"-DSDK=<sdk-dir> -DMODE=sdk|env|cxx|absolute")
endif()

file(REMOVE_RECURSE "${TMP}")
file(MAKE_DIRECTORY "${TMP}")
file(COPY_FILE "${SPEC}" "${TMP}/spec.tau")

# The command runs in TMP, so the SDK and the compiler are spelled from there;
# the spec and the program are absolute, only those two paths are under test.
file(RELATIVE_PATH _sdk_rel "${TMP}" "${SDK}")
set(_command "${TAU}")
set(_options --sdk-dir "${SDK}")
if(MODE STREQUAL "sdk")
	set(_options --sdk-dir "${_sdk_rel}")
elseif(MODE STREQUAL "env")
	set(_command "${CMAKE_COMMAND}" -E env "TAU_SDK_DIR=${_sdk_rel}" "${TAU}")
	set(_options "")
elseif(MODE STREQUAL "cxx")
	include("${SDK}/tau-toolchain.txt")
	get_filename_component(_cxx_name "${TAU_SDK_TOOLCHAIN_CXX}" NAME)
	file(MAKE_DIRECTORY "${TMP}/bin")
	file(CREATE_LINK "${TAU_SDK_TOOLCHAIN_CXX}" "${TMP}/bin/${_cxx_name}"
		SYMBOLIC)
	list(APPEND _options --cxx "./bin/${_cxx_name}")
endif()

execute_process(COMMAND ${_command} compile ${_options} "${TMP}/spec.tau"
		-o "${TMP}/out"
	WORKING_DIRECTORY "${TMP}"
	RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err TIMEOUT 600)
if(NOT _rc STREQUAL "0")
	set(_logs "")
	foreach(_log compile.log configure.log)
		if(EXISTS "${TMP}/spec.tau.build/${_log}")
			file(READ "${TMP}/spec.tau.build/${_log}" _text)
			string(APPEND _logs "${_log}:\n${_text}\n")
		endif()
	endforeach()
	message(FATAL_ERROR "tau compile failed in MODE=${MODE}\n${_out}${_err}\n"
		"${_logs}")
endif()
if(NOT EXISTS "${TMP}/out${EXE_SUFFIX}")
	message(FATAL_ERROR "tau compile built no program in MODE=${MODE}")
endif()
message("COMPILED: ${MODE}")

file(REMOVE_RECURSE "${TMP}")
