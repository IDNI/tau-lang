#
# `tau import-tlsf` on a malformed TLSF file: the message starts with the
# line it is about and says what is wrong, tau exits with 1, prints nothing
# else and writes no file. Each case runs with -o and matches the whole
# output: the message line, then `exit=1`.
#

set(_tlsf_diag_fail "console|written|terminate called|Assertion|Aborted|Segmentation fault")

# add_tlsf_diagnostic_test(<name> <message regex>), over the fixture
# tests/syntcomp/malformed_<name>.tlsf. A `;` of the message is written
# `[;]`: CTest splits a pass pattern at a bare `;` into alternatives, any
# one of which passes the case, so `missing ';'` would accept the text
# before the `;` alone.
function(add_tlsf_diagnostic_test name expected)
	string(REPLACE ";" "[;]" expected "${expected}")
	set(_regex "^${expected}\nexit=1\n$")
	list(LENGTH _regex _alternatives)
	if(NOT _alternatives EQUAL 1)
		message(FATAL_ERROR "tlsf_import_diagnostics-${name}: the pass pattern splits at a ';'")
	endif()
	add_raw_repl_test(tlsf_import_diagnostics-${name}
		"d=$(mktemp -d) && ${TAU_RUN} import-tlsf \"${CMAKE_SOURCE_DIR}/tests/syntcomp/malformed_${name}.tlsf\" -o \"$d/s.tau\"; r=$?; if [ -e \"$d/s.tau\" ]; then echo written; fi; rm -rf \"$d\"; echo exit=$r"
		"${_regex}"
		FAIL_REGEX "${_tlsf_diag_fail}" REQUIRES hostfs)
endfunction()

add_tlsf_diagnostic_test(unknown_section
	"line 10: unknown section MYSTERY: the MAIN of TLSF basic has INPUTS, OUTPUTS, INITIALLY, PRESET, REQUIRE, ASSUME, ASSERT and GUARANTEE \\(name=MYSTERY\\)")
add_tlsf_diagnostic_test(undeclared_signal
	"line 13: signal ghost is not declared: the TLSF formula names a signal that is neither an input nor an output \\(name=ghost\\)")
add_tlsf_diagnostic_test(missing_semicolon
	"line 11: missing ';' after the last formula of a section")
add_tlsf_diagnostic_test(signal_semicolon
	"line 10: missing ';' after the signal ack \\(name=ack\\)")
# a ';' between two signals or two formulas, not only after the last one
add_tlsf_diagnostic_test(signals_semicolon
	"line 9: missing ';' after the signal req \\(name=req\\)")
add_tlsf_diagnostic_test(formulas_semicolon
	"line 11: missing ';' between two formulas")
add_tlsf_diagnostic_test(syntax
	"line 11, column 28: the file is not a TLSF basic specification: unexpected ';'")
# the body of an unknown section is not read: a brace in a comment there
# changes nothing
add_tlsf_diagnostic_test(unknown_commented
	"line 10: unknown section MYSTERY: the MAIN of TLSF basic has INPUTS, OUTPUTS, INITIALLY, PRESET, REQUIRE, ASSUME, ASSERT and GUARANTEE \\(name=MYSTERY\\)")
