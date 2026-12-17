# Pack-awareness for the REPL suite.
#
# A REPL case naming a Boolean algebra outside the configured -DTAU_BAS= is
# skipped rather than failed, judged by the spec text and not the file: a
# fifty-case file with three bv mentions still contributes forty-seven.
#
# A case whose need the spec text does not show declares it on its helper
# call: `REQUIRES ltlsynt` for a live ltlsynt on PATH, `REQUIRES hostfs` for a
# real host file, `REQUIRES subprocess` for a host compiler the case spawns,
# `REQUIRES shstub` for a sh script tau starts as a tool (tests/repl/stubs),
# and `REQUIRES <ba-id>` for an algebra the text does not name.
#
# Skipped names are recorded in a global property per reason and summarised
# once, so a build reports what it dropped and why instead of quietly running
# fewer tests.

# Configure-time capability probe. Checked once here rather than per test,
# since the REPL binary itself would have to spawn ltlsynt just to answer
# whether it can spawn ltlsynt.
include("${CMAKE_CURRENT_LIST_DIR}/tau_repl_ltlsynt.cmake")

# tau searches spot-bin before PATH, so a case with stub tools names their
# folder as TAU_SPOT_BIN and puts this prefix before $PATH, where the tools
# the folder does not hold are still found.
if(TAU_SPOT_BIN)
	set(TAU_STORE_SPOT_PATH "${TAU_SPOT_BIN}:")
else()
	set(TAU_STORE_SPOT_PATH "")
endif()

# A wasm module and tau.exe under wine cannot start the host ltlsynt, so a
# host ltlsynt found on PATH does not count as usable there.
if(TAU_LTLSYNT_PROGRAM AND NOT EMSCRIPTEN AND NOT (WIN32 AND NOT CMAKE_HOST_WIN32))
	set(TAU_REPL_LTLSYNT_USABLE TRUE)
else()
	set(TAU_REPL_LTLSYNT_USABLE FALSE)
endif()

# Sets <out> to TRUE when <cmd> names a BA that is not in the configured pack.
# The ids come from the registry, so an algebra added in-tree or registered from
# outside is matched without editing a list here.
#
# Every word holding a '/' is dropped before matching: file paths say where the
# checkout and its data live, not what the spec needs, and a checkout under a
# directory such as `fix-qlt` must not hide cases from a qlt-less pack. The
# separators keep a Tau fraction's type in view: `{1/2}:qlt` still names qlt.
function(tau_repl_unsupported out cmd)
	string(REGEX REPLACE
		"[^][ \t\r\n\"'();:=,{}<>|&]*/[^][ \t\r\n\"'();:=,{}<>|&]*"
		"" _spec "${cmd}")
	foreach(_id ${TAU_REGISTERED_BA_IDS})
		if("${_spec}" MATCHES "[^A-Za-z0-9_]${_id}"
			AND NOT _id IN_LIST TAU_PACK_BA_IDS)
			set(${out} TRUE PARENT_SCOPE)
			return()
		endif()
	endforeach()
	set(${out} FALSE PARENT_SCOPE)
endfunction()

# A wasm REPL test can open host files through the NODEFS mount the CLI's
# node pre-js installs (src/tau_stdin_node.pre.js) under the Emscripten node
# emulator. The browser REPL page has no such mount, so TAU_BUILD_REPL_BROWSER_TESTS
# turns it off and a hostfs case skips with the same HOSTFS reason.
if(EMSCRIPTEN AND CMAKE_CROSSCOMPILING_EMULATOR
   AND NOT TAU_BUILD_REPL_BROWSER_TESTS)
	set(TAU_REPL_NODEFS_HOSTFS TRUE)
else()
	set(TAU_REPL_NODEFS_HOSTFS FALSE)
endif()

# Every skip reason, and the summary line it prints. A HOSTFS or SUBPROCESS
# case registers disabled, so ctest lists it as not run instead of missing.
set(TAU_REPL_SKIP_REASONS PACK LTLSYNT SHSTUB HOSTFS SUBPROCESS SDK)
set(TAU_REPL_DISABLED_REASONS HOSTFS SUBPROCESS)
set(TAU_REPL_SKIP_WHY_PACK "naming a BA outside TAU_BAS=${TAU_BAS}")
set(TAU_REPL_SKIP_WHY_LTLSYNT "needing ltlsynt, which this build cannot find or a wasm module or tau.exe under wine cannot start")
set(TAU_REPL_SKIP_WHY_SHSTUB "needing a sh script as a tool, which tau.exe or a wasm module cannot start")
set(TAU_REPL_SKIP_WHY_HOSTFS "opening a host file this build's filesystem cannot reach")
set(TAU_REPL_SKIP_WHY_SUBPROCESS "spawning a host compiler, which a wasm module or tau.exe under wine cannot run")
set(TAU_REPL_SKIP_WHY_SDK "needing a platform SDK this build tree does not hold")

# Sets <out> to the reason a case cannot run, or to an empty string. hostfs
# gates on EMSCRIPTEN and the node emulator, not CMAKE_CROSSCOMPILING: a mingw
# or arm cross-build still runs against a real filesystem on its target.
function(tau_repl_skip_reason out cmd requires)
	tau_repl_unsupported(_pack "${cmd}")
	foreach(_need ${requires})
		if(_need IN_LIST TAU_REGISTERED_BA_IDS AND NOT _need IN_LIST TAU_PACK_BA_IDS)
			set(_pack TRUE)
		endif()
	endforeach()
	# A Windows target on another host runs tau.exe under wine, which cannot
	# start the host cmake and compiler.
	if("subprocess" IN_LIST requires
			AND (EMSCRIPTEN OR (WIN32 AND NOT CMAKE_HOST_WIN32)))
		set(${out} SUBPROCESS PARENT_SCOPE)
	elseif(_pack)
		set(${out} PACK PARENT_SCOPE)
	elseif("ltlsynt" IN_LIST requires AND NOT TAU_REPL_LTLSYNT_USABLE)
		set(${out} LTLSYNT PARENT_SCOPE)
	# tau.exe, native or under wine, starts no sh script, and a wasm module
	# starts no process at all.
	elseif("shstub" IN_LIST requires AND (WIN32 OR EMSCRIPTEN))
		set(${out} SHSTUB PARENT_SCOPE)
	elseif("hostfs" IN_LIST requires AND EMSCRIPTEN AND NOT TAU_REPL_NODEFS_HOSTFS)
		set(${out} HOSTFS PARENT_SCOPE)
	else()
		set(${out} "" PARENT_SCOPE)
	endif()
endfunction()

# The prologue of every case helper, after `cmake_parse_arguments(PARSE_ARGV
# <n> _tau ...)`: sets _tau_reason, and records and drops a case that must
# not exist in this build. <cmd_var> names the variable the pack check reads,
# as a macro argument loses escapes.
macro(tau_repl_gate_case test cmd_var)
	if(_tau_UNPARSED_ARGUMENTS)
		message(FATAL_ERROR
			"${test}: unexpected argument(s) ${_tau_UNPARSED_ARGUMENTS}")
	endif()
	foreach(_tau_need ${_tau_REQUIRES})
		if(NOT _tau_need MATCHES "^(ltlsynt|shstub|hostfs|subprocess)$"
		   AND NOT _tau_need IN_LIST TAU_REGISTERED_BA_IDS)
			message(FATAL_ERROR "${test}: unknown need '${_tau_need}' "
				"(expected ltlsynt, shstub, hostfs, subprocess or a registered BA id)")
		endif()
	endforeach()
	tau_repl_skip_reason(_tau_reason "${${cmd_var}}" "${_tau_REQUIRES}")
	if(_tau_reason AND NOT _tau_reason IN_LIST TAU_REPL_DISABLED_REASONS)
		tau_repl_record_skip("${test}" ${_tau_reason})
		return()
	endif()
endmacro()

# The epilogue of every case helper, after its add_test(): a case the gate
# kept although it cannot run registers disabled.
macro(tau_repl_disable_skipped test)
	if(_tau_reason)
		tau_repl_record_skip("${test}" ${_tau_reason})
	endif()
endmacro()

# Under TAU_TEST_MEASURE the launcher files the processes of a case under
# its name. Called after the last set_tests_properties() of the case, which
# would replace the entry.
function(tau_repl_measure_case test)
	if(TAU_TEST_MEASURE)
		set_property(TEST "${test}" APPEND PROPERTY ENVIRONMENT
			"TAU_TEST_NAME=${test}")
	endif()
endfunction()

# Records that the test <name> was skipped for <reason>, for the summary.
function(tau_repl_record_skip name reason)
	if(NOT reason IN_LIST TAU_REPL_SKIP_REASONS)
		message(FATAL_ERROR "${name}: unknown skip reason '${reason}' "
			"(expected one of ${TAU_REPL_SKIP_REASONS})")
	endif()
	set_property(GLOBAL APPEND PROPERTY TAU_REPL_SKIPPED_${reason} "${name}")
	if(reason IN_LIST TAU_REPL_DISABLED_REASONS)
		set_tests_properties("${name}" PROPERTIES DISABLED TRUE)
	endif()
endfunction()

# Prints how many REPL cases this build could not run, and why.
function(tau_repl_report_skips)
	foreach(_reason ${TAU_REPL_SKIP_REASONS})
		get_property(_names GLOBAL PROPERTY TAU_REPL_SKIPPED_${_reason})
		list(LENGTH _names _n)
		if(_n GREATER 0)
			message(STATUS "REPL suite: ${_n} case(s) skipped, "
				"${TAU_REPL_SKIP_WHY_${_reason}}")
		endif()
	endforeach()
endfunction()

# What is printed when a program a case starts ends abnormally, and what fails
# a case that shows it (tau_repl_check_case). A matching pass pattern
# overrides the exit status of a case, so a tau that printed the expected
# answer and then aborted would pass.
set(TAU_REPL_ABNORMAL_END "tau-repl-test: the program ended abnormally")

# The shell of a REPL case, and the recorder of how each tau it starts ends
# (tau_repl_shell.cpp): the launcher runs tau under the recorder, which writes
# the end as the kernel reports it to a file of the case, and the shell, which
# runs the case's own command line in the real bash, ends itself by the
# signal a recorded tau ended by. ctest fails a test that a signal ended,
# whatever its output, also under WILL_FAIL; and the record holds even where
# the case filters the output of tau or keeps its status. TAU_REPL_BASH is
# that shell, a program named `bash`, so that a reader of the registered
# command lines (bindings/js/tests/repl-suite-in-chrome.js) still finds
# `bash -c <line>`. A host that cannot run a program of this build (Windows,
# a cross or wasm build) keeps the system bash and a launcher that execs tau.
set(TAU_REPL_RECORD "")
set(TAU_REPL_BASH bash)
# The prefix of a case whose command is no bash command line, such as a
# cmake -P checker that starts tau itself: empty where there is no shell.
set(TAU_REPL_EXEC "")
# test_repl_pack_gate.cmake includes this file in script mode, where
# add_executable is not scriptable.
if(NOT CMAKE_SCRIPT_MODE_FILE AND NOT CMAKE_HOST_WIN32
		AND NOT CMAKE_CROSSCOMPILING AND NOT EMSCRIPTEN)
	if(NOT TARGET tau_repl_shell)
		find_program(TAU_REPL_REAL_BASH bash REQUIRED)
		add_executable(tau_repl_shell
			"${CMAKE_CURRENT_LIST_DIR}/tau_repl_shell.cpp")
		set_target_properties(tau_repl_shell PROPERTIES OUTPUT_NAME bash
			RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tau-repl-shell")
		target_compile_definitions(tau_repl_shell PRIVATE
			"TAU_REPL_REAL_BASH=\"${TAU_REPL_REAL_BASH}\"")
		# a build of tau alone keeps its REPL cases runnable
		if(TARGET ${TAU_EXECUTABLE_NAME})
			add_dependencies(${TAU_EXECUTABLE_NAME} tau_repl_shell)
		endif()
	endif()
	set(TAU_REPL_RECORD "\"$<TARGET_FILE:tau_repl_shell>\" --record ")
	set(TAU_REPL_BASH "$<TARGET_FILE:tau_repl_shell>")
	set(TAU_REPL_EXEC "$<TARGET_FILE:tau_repl_shell>" --exec)
endif()

# The stand-in for a self-test of a case that ctest starts without a shell
# (check_direct_crash.cmake), on every host that runs the programs it builds.
if(NOT CMAKE_SCRIPT_MODE_FILE AND NOT CMAKE_CROSSCOMPILING AND NOT EMSCRIPTEN
		AND NOT TARGET tau_repl_crash_stub)
	add_executable(tau_repl_crash_stub
		"${CMAKE_CURRENT_LIST_DIR}/tau_repl_crash_stub.cpp")
	if(TARGET ${TAU_EXECUTABLE_NAME})
		add_dependencies(${TAU_EXECUTABLE_NAME} tau_repl_crash_stub)
	endif()
endif()

# Writes the sh launcher <path>, which runs `<prefix><command> "$@"` with
# <command> under the recorder TAU_REPL_RECORD, or execs it where there is
# none. The prefix (the measuring launcher) stays outside the recorder: GNU
# time turns the signal of its program into an exit status. tau loads the
# whole .tau_history of its working directory at start and appends to it,
# and the cases share one directory: the launcher removes it first, so the
# suite neither reads nor grows it.
function(tau_repl_write_launcher path prefix command)
	file(GENERATE OUTPUT "${path}"
		CONTENT "#!/bin/sh\nrm -f .tau_history\nexec ${prefix}${TAU_REPL_RECORD}${command} \"$@\"\n"
		FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE
			GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
endfunction()

# add_test() adds CMAKE_CROSSCOMPILING_EMULATOR only ahead of a target
# COMMAND, and a REPL case runs tau inside a shell string, so every case goes
# through this launcher instead.
if(NOT DEFINED TAU_RUN)
	if(CMAKE_CROSSCOMPILING_EMULATOR)
		string(REPLACE ";" " " _tau_run_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")
		set(_tau_run_emulator "${_tau_run_emulator} ")
	else()
		set(_tau_run_emulator "")
	endif()
	# Under TAU_TEST_MEASURE the launcher measures every tau a case starts,
	# ahead of the emulator (cmake/tau-test-measure.cmake).
	set(_tau_run_measure "")
	if(TAU_TEST_MEASURE_LAUNCHER)
		string(REPLACE ";" "\" \"" _tau_run_measure "${TAU_TEST_MEASURE_LAUNCHER}")
		set(_tau_run_measure "\"${_tau_run_measure}\" ")
	endif()
	tau_repl_write_launcher("${CMAKE_BINARY_DIR}/tau-run" "${_tau_run_measure}"
		"${_tau_run_emulator}\"$<TARGET_FILE:${TAU_EXECUTABLE_NAME}>\"")
	set(TAU_RUN "${CMAKE_BINARY_DIR}/tau-run")
endif()

# Sets <out> to <path> as one word of a `bash -c` command line. A path of
# characters the shell takes as they are stays bare, so the command lines of
# a usual build tree do not change (the browser suite,
# bindings/js/tests/repl-suite-in-chrome.js, reads them). Any other path goes
# in single quotes: inside them a space, a `$` or a `"` of the path is itself,
# and a single quote in the path closes the quotes, writes \' and opens them
# again.
function(tau_repl_shell_word out path)
	if("${path}" MATCHES "^[A-Za-z0-9_./+,:=@%-]+$")
		set(${out} "${path}" PARENT_SCOPE)
		return()
	endif()
	string(REPLACE "'" "'\\''" _word "${path}")
	set(${out} "'${_word}'" PARENT_SCOPE)
endfunction()

# TAU_RUN_FILE is the path of the launcher, for a case that passes it as an
# argument of its own. From here on TAU_RUN is that path as one shell word,
# for a case that writes the launcher into a command line: the path of a
# build directory with a space in its name is split there otherwise.
if(NOT DEFINED TAU_RUN_FILE)
	set(TAU_RUN_FILE "${TAU_RUN}")
	tau_repl_shell_word(TAU_RUN "${TAU_RUN_FILE}")
endif()

# The launcher of a case that runs tau without a shell. TAU_RUN_FILE is a sh
# script, so a Windows host takes the binary itself. A cross host keeps
# TAU_RUN_FILE, which puts the emulator in front of tau.exe.
if(CMAKE_HOST_WIN32)
	set(TAU_LAUNCHER "$<TARGET_FILE:${TAU_EXECUTABLE_NAME}>")
else()
	set(TAU_LAUNCHER "${TAU_RUN_FILE}")
endif()
