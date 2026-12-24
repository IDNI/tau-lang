include(add_repl_test)

# Self-tests of the shell of a case and of the launcher's recorder: stand-ins
# for tau print the answer a case expects and then abort, exit 0 or exit 134
# (check_case_shell.cmake runs them through the shell, and through ctest). A
# matching pass pattern overrides the exit status of a ctest case, so without
# the shell a case whose tau aborts after its answer passes. The stand-in that
# exits 0 is the control: its case keeps passing.
set(_tau_ae_dir "${CMAKE_CURRENT_BINARY_DIR}/helper_abnormal_end")
if(TARGET tau_repl_shell)
	# the aborting stand-in leaves no core file behind
	foreach(_tau_ae "aborts|ulimit -c 0\nkill -ABRT $$" "ends|exit 0"
			"exits|exit 134")
		string(REPLACE "|" ";" _tau_ae "${_tau_ae}")
		list(GET _tau_ae 0 _name)
		list(GET _tau_ae 1 _end)
		file(WRITE "${_tau_ae_dir}/${_name}.sh" "echo '%1: T'\n${_end}\n")
		tau_repl_write_launcher("${_tau_ae_dir}/${_name}-run" ""
			"sh \"${_tau_ae_dir}/${_name}.sh\"")
	endforeach()
	# a stand-in that answers SIGTERM, once it is ready for it, with exit 7
	file(WRITE "${_tau_ae_dir}/traps.sh"
		"trap 'echo got-term; exit 7' TERM\n: > \"${_tau_ae_dir}/traps.ready\"\n"
		"i=0\nwhile [ $i -lt 20 ]; do sleep 1; i=$((i + 1)); done\n")
	tau_repl_write_launcher("${_tau_ae_dir}/traps-run" ""
		"sh \"${_tau_ae_dir}/traps.sh\"")
	tau_repl_write_launcher("${_tau_ae_dir}/missing-run" ""
		"\"${_tau_ae_dir}/no-such-program\"")
	add_test(NAME test_repl-helper_self_test-abnormal_end
		COMMAND ${CMAKE_COMMAND} "-DSHELL=${TAU_REPL_BASH}"
			"-DABORTS=${_tau_ae_dir}/aborts-run"
			"-DENDS=${_tau_ae_dir}/ends-run"
			"-DEXITS=${_tau_ae_dir}/exits-run"
			"-DTRAPS=${_tau_ae_dir}/traps-run"
			"-DREADY=${_tau_ae_dir}/traps.ready"
			"-DBLASTING=${CMAKE_CURRENT_SOURCE_DIR}/../compare_blasting.sh"
			"-DMISSING=${_tau_ae_dir}/missing-run"
			"-DOPEN=${CMAKE_CURRENT_SOURCE_DIR}/../tau_repl_open.cmake"
			"-DTMP=${_tau_ae_dir}/inner"
			-P "${CMAKE_CURRENT_SOURCE_DIR}/../check_case_shell.cmake")
elseif(CMAKE_HOST_WIN32)
	# A Windows host runs a piped case in PowerShell, which prints the
	# abnormal-end line for a negative status (an NTSTATUS); the aborting
	# stand-in exits with 0xC0000409, the status of an abort() of the UCRT.
	# An aborting case is WILL_FAIL, so it passes only while the helper fails
	# it.
	file(WRITE "${_tau_ae_dir}/aborts.cmd" "@echo %%1: T\r\n@exit /b -1073740791\r\n")
	file(WRITE "${_tau_ae_dir}/ends.cmd" "@echo %%1: T\r\n@exit /b 0\r\n")
	function(tau_repl_abnormal_end_case name launcher)
		set(TAU_LAUNCHER "${launcher}")
		add_multiline_repl_test(helper_self_test-${name}_piped ": T" "x")
	endfunction()
	tau_repl_abnormal_end_case(abnormal_end_fails "${_tau_ae_dir}/aborts.cmd")
	set_tests_properties(test_repl-helper_self_test-abnormal_end_fails_piped
		PROPERTIES WILL_FAIL TRUE)
	tau_repl_abnormal_end_case(normal_end_passes "${_tau_ae_dir}/ends.cmd")
endif()

# A case that ctest starts without a shell, as add_repl_test does on a Windows
# host: ctest fails a crash under any pass pattern and under WILL_FAIL.
if(TARGET tau_repl_crash_stub)
	add_test(NAME test_repl-helper_self_test-direct_crash
		COMMAND ${CMAKE_COMMAND}
			"-DSTUB=$<TARGET_FILE:tau_repl_crash_stub>"
			"-DTMP=${_tau_ae_dir}/direct"
			-P "${CMAKE_CURRENT_SOURCE_DIR}/../check_direct_crash.cmake")
endif()
