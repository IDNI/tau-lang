#
# The printer round trip: every formula of print_roundtrip.tsv, printed on
# its paths (echo, n, dnf, qelim, cores, display), reads back as itself
# (check_print_roundtrip.cmake says how). The corpus holds REPL commands and
# the cases of the printer reviews; a line marked `known <cause>` prints a
# text that does not read back yet, and fails when it does.
#

include(add_repl_test)

set(_rt_corpus "${CMAKE_CURRENT_LIST_DIR}/../print_roundtrip.tsv")
set(_rt_checker "${CMAKE_CURRENT_LIST_DIR}/../check_print_roundtrip.cmake")
# reconfigure when the corpus changes, so the number of parts follows it
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_rt_corpus}")
file(READ "${_rt_corpus}" _rt_text)
tau_repl_skip_reason(_rt_reason "${_rt_text}" "")
if(NOT _rt_reason)
	# the number of corpus lines (not comments, not empty), checked in
	# parts of 12 (each line starts up to forty tau processes); no list
	# commands, which do not leave brackets alone
	set(_rt_n 0)
	string(APPEND _rt_text "\n")
	while(TRUE)
		string(FIND "${_rt_text}" "\n" _rt_eol)
		if(_rt_eol EQUAL -1)
			break()
		endif()
		string(SUBSTRING "${_rt_text}" 0 ${_rt_eol} _rt_row)
		math(EXPR _rt_eol "${_rt_eol} + 1")
		string(SUBSTRING "${_rt_text}" ${_rt_eol} -1 _rt_text)
		if(NOT _rt_row STREQUAL "" AND NOT _rt_row MATCHES "^#")
			math(EXPR _rt_n "${_rt_n} + 1")
		endif()
	endwhile()
	set(_rt_first 1)
	set(_rt_part 1)
	while(NOT _rt_first GREATER _rt_n)
		math(EXPR _rt_last "${_rt_first} + 11")
		add_test(NAME "test_repl-print_roundtrip-${_rt_part}"
			COMMAND "${CMAKE_COMMAND}" "-DTAU=${TAU_LAUNCHER}"
				"-DCORPUS=${_rt_corpus}" "-DFIRST=${_rt_first}"
				"-DLAST=${_rt_last}" -P "${_rt_checker}")
		set_tests_properties("test_repl-print_roundtrip-${_rt_part}"
			PROPERTIES FAIL_REGULAR_EXPRESSION "CMake Error" TIMEOUT 1800)
		tau_repl_measure_case("test_repl-print_roundtrip-${_rt_part}")
		math(EXPR _rt_first "${_rt_last} + 1")
		math(EXPR _rt_part "${_rt_part} + 1")
	endwhile()
else()
	tau_repl_record_skip("test_repl-print_roundtrip" ${_rt_reason})
endif()

# the checker reads what a Release and a Devel build print alike (the core
# of a trailing unrealizable_core after another result failed in Release
# only); it needs no tau
add_test(NAME "test_repl-print_roundtrip-reads_both_builds_alike"
	COMMAND "${CMAKE_COMMAND}" -DSELFTEST=1 -P "${_rt_checker}")
set_tests_properties("test_repl-print_roundtrip-reads_both_builds_alike"
	PROPERTIES FAIL_REGULAR_EXPRESSION "CMake Error")

# print-types: every type that is not tau, as the round trip compares trees
add_repl_test(print_roundtrip-print_types_on "x:bv[8]^y:bv[8]"
	"%1: x:bv\\[8\\]\\^y:bv\\[8\\]" FLAGS --print-types true)
# print-types off: a term printed whole still types its first free variable
# that is not tau, as an atom does; `x^y` alone reads back over tau
add_repl_test(print_roundtrip-print_types_off_by_default "x:bv[8]^y:bv[8]"
	"%1: x:bv\\[8\\]\\^y(\r|\n|$)" FAIL_REGEX "%1: x\\^y" REQUIRES bv)
# the printed term, read alone in a fresh tau, has the type it had
add_raw_repl_test(print_roundtrip-print_types_off_term_reads_back
	"c=$(${TAU_RUN} -e 'x:bv[8]^y:bv[8]' 2>&1 | grep '^%1: ' | sed 's/^%1: //'); echo \"text=$c\"; ${TAU_RUN} -e \"whatis $c\" 2>&1"
	"text=x:bv\\[8\\]\\^y[^~]*BA type: :bv\\[8\\]"
	FAIL_REGEX "BA type: :tau|Error|Assertion|terminate called" TIMEOUT 120
	REQUIRES bv)
# controls: a term over tau needs no type, and a constant in the term
# carries it
add_repl_test(print_roundtrip-print_types_off_tau_term_untyped "x^y"
	"%1: x\\^y(\r|\n|$)")
add_repl_test(print_roundtrip-print_types_off_constant_types_the_term
	"x:bv[8]^{1}:bv[8]"
	"%1: (x\\^\\{ 1 \\}:bv\\[8\\]|\\{ 1 \\}:bv\\[8\\]\\^x)(\r|\n|$)"
	REQUIRES bv)
add_repl_test(print_roundtrip-print_types_set "set print-types on. x:bv[8]^y:bv[8]"
	"%1: x:bv\\[8\\]\\^y:bv\\[8\\]")
# a time variable takes no type in the text: cores printed o1[t:nat]
add_repl_test(print_roundtrip-core_prints_no_time_type
	"unrealizable_core G(o1[t+1]:bv[1] = 1) && F(o1[t+1]:bv[1] = 0)"
	"always \\(\\[t < 1\\] \\|\\| o1\\[t\\]:bv\\[1\\] = 1\\)" FAIL_REGEX "t:nat|Error" REQUIRES bv)
# defs prints the streams of the session with their files. The browser REPL
# page shows a tab as spaces.
add_repl_test(print_roundtrip-defs_shows_the_files_of_the_streams
	"i1 : sbf := in file(\\\"cov_in.txt\\\"). o1 : sbf := out file(\\\"cov_out.txt\\\"). defs"
	"IO variables: *\n[\t ]+i1:sbf := in file[(]\"cov_in.txt\"[)]\n[\t ]+o1:sbf := out file[(]\"cov_out.txt\"[)]")
# \x5c is the backslash that tau reads. The name prints with its escapes.
add_multiline_repl_test(print_roundtrip-defs_escapes_a_file_name
	"IO variables: *\n[\t ]+i1:sbf := in file[(]\"a\\\\\"\\\\u00e9[.]in\"[)]"
	STDIN "i1 : sbf := in file(\"a\\x5c\"\\x5cu00e9.in\")\\ndefs\\nq\\n")
# The echo of a file stream's definition reads back: the name prints in its
# file(...) call.
add_repl_test(print_roundtrip-file_stream_definition_echo_reads_back
	"i1 : sbf := in file(\\\"cov_in.txt\\\")"
	"\\[1\\] i1:sbf := in file[(]\"cov_in.txt\"[)]\\.")
# A constant of a stored definition, which inference has not typed yet,
# echoes as written, with no type.
add_repl_test(print_roundtrip-definition_constant_echo_has_no_untyped_type
	"f[0](w,x,y,z) := x & { G o1[t] = 0 } != 0"
	"\\[1\\] f\\[0\\]\\(w, x, y, z\\) := [^\n]*[{] G o1\\[t\\] = 0 [}] != 0\\)?\\."
	FAIL_REGEX "\\[1\\] f\\[0\\][^\n]*:untyped")
