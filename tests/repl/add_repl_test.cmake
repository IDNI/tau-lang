include(tau_repl_pack)
include("${CMAKE_CURRENT_LIST_DIR}/tau_repl_verdict.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/tau_repl_open.cmake")

# What fails a case by default: an error of the log, or a report, which prints
# red and need not hold the word.
string(ASCII 27 _tau_repl_esc)
set(TAU_REPL_DEFAULT_FAIL_REGEX "Error|${_tau_repl_esc}\\[31m")

# A T whose program `run` cannot make stands with this warning. It is no error,
# and a gap all the same: a case fails on it, whatever its FAIL_REGEX, unless
# its pass regex expects it.
set(TAU_REPL_NO_PROGRAM "the program of this verdict could not")

# The options of every helper here that checks the output of tau.
set(TAU_REPL_CHECK_OPTIONS NO_FAIL_REGEX)
set(TAU_REPL_CHECK_ONE_VALUE TIMEOUT)
set(TAU_REPL_CHECK_MULTI_VALUE ENV FAIL_REGEX REQUIRES)

function(tau_repl_refuse_empty_branch test regex)
	tau_repl_has_empty_branch(_empty "${regex}")
	if(_empty)
		message(FATAL_ERROR "${test}: empty regex branch in \"${regex}\"")
	endif()
endfunction()

# ctest 3.22 reads at most nine groups `(...)` in a regex and drops one that has
# more: a case without its pass regex always fails, and one without its fail
# regex passes whatever it prints.
function(tau_repl_refuse_many_groups test regexes)
	foreach(_regex IN LISTS regexes)
		# without escaped characters and bracket expressions, whose `(` opens
		# no group
		string(REGEX REPLACE "\\\\.|\\[\\^?\\]?[^]]*\\]" "" _groups "${_regex}")
		string(REGEX REPLACE "[^(]" "" _groups "${_groups}")
		string(LENGTH "${_groups}" _count)
		if(_count GREATER 9)
			message(FATAL_ERROR "${test}: ${_count} groups, more than the nine "
				"that ctest reads, in \"${_regex}\"")
		endif()
	endforeach()
endfunction()

# tau_repl_file_env(<VAR=value>...)
#
# The environment of every case that the calling file registers after it. The
# ENV of a case comes on top.
function(tau_repl_file_env)
	set_property(GLOBAL PROPERTY
		"TAU_REPL_FILE_ENV_${CMAKE_CURRENT_LIST_FILE}" "${ARGN}")
endfunction()

# The epilogue of a helper that checks the output of tau, over the _tau_<OPTION>
# values its cmake_parse_arguments sets. The fail pattern is
# TAU_REPL_DEFAULT_FAIL_REGEX unless FAIL_REGEX replaces it or NO_FAIL_REGEX
# drops it.
function(tau_repl_check_case test regex)
	if(_tau_FAIL_REGEX AND _tau_NO_FAIL_REGEX)
		message(FATAL_ERROR "${test}: FAIL_REGEX and NO_FAIL_REGEX exclude each other")
	endif()
	if(NOT "${regex}" STREQUAL "")
		tau_repl_refuse_empty_branch("${test}" "${regex}")
		tau_repl_whole_verdicts(regex "${regex}")
		# ctest reads the property as a list and passes a case when any
		# element matches, so a `;` of the message must not split it.
		string(REPLACE ";" "\\;" regex "${regex}")
		tau_repl_refuse_many_groups("${test}" "${regex}")
		set_tests_properties("${test}" PROPERTIES PASS_REGULAR_EXPRESSION "${regex}")
	endif()
	if(_tau_FAIL_REGEX)
		set_tests_properties("${test}" PROPERTIES FAIL_REGULAR_EXPRESSION "${_tau_FAIL_REGEX}")
	elseif(NOT _tau_NO_FAIL_REGEX)
		set_tests_properties("${test}" PROPERTIES
			FAIL_REGULAR_EXPRESSION "${TAU_REPL_DEFAULT_FAIL_REGEX}")
	endif()
	# A tau that ended abnormally fails the case whatever it printed before,
	# under any FAIL_REGEX and under NO_FAIL_REGEX too. The pattern goes first:
	# behind the unclosed `[` of the default pattern, a `;` would not separate.
	get_test_property("${test}" FAIL_REGULAR_EXPRESSION _fail)
	if(_fail)
		set(_fail "${TAU_REPL_ABNORMAL_END};${_fail}")
	else()
		set(_fail "${TAU_REPL_ABNORMAL_END}")
	endif()
	if(NOT "${regex}" MATCHES "${TAU_REPL_NO_PROGRAM}")
		set(_fail "${TAU_REPL_NO_PROGRAM};${_fail}")
	endif()
	tau_repl_refuse_many_groups("${test}" "${_fail}")
	set_tests_properties("${test}" PROPERTIES FAIL_REGULAR_EXPRESSION "${_fail}")
	# A TIMEOUT guards the time of an optimized build. An -O0 build runs a
	# REPL case 12 to 20 times slower, more on a 3-core macOS runner, and
	# the address sanitizer slows an optimized build several times, so
	# there the case keeps the default timeout.
	if(_tau_TIMEOUT AND NOT CMAKE_BUILD_TYPE MATCHES "^(Debug|Devel|Coverage)$"
	   AND NOT TAU_ADDRESS_SANITIZER)
		set_tests_properties("${test}" PROPERTIES TIMEOUT "${_tau_TIMEOUT}")
	endif()
	get_property(_env GLOBAL PROPERTY
		"TAU_REPL_FILE_ENV_${CMAKE_CURRENT_LIST_FILE}")
	list(APPEND _env ${_tau_ENV})
	# The browser suite reads the node build's registration, where a ltlsynt
	# or hostfs case is present, so the label carries its skip over. It
	# cannot reproduce the process environment of an ENV case either.
	if(_env)
		set_tests_properties("${test}" PROPERTIES ENVIRONMENT "${_env}")
	endif()
	if(_env OR "${_tau_REQUIRES}" MATCHES "(^|;)(ltlsynt|hostfs)(;|$)")
		set_tests_properties("${test}" PROPERTIES LABELS browser_skip)
	endif()
	tau_repl_measure_case("${test}")
	tau_test_mark_slow("${test}")
	tau_repl_disable_skipped("${test}")
endfunction()

# The start of every PowerShell block that pipes text into tau: PowerShell
# writes a byte order mark ahead of the text when the console code page is
# UTF-8, and tau would read it as the first character of the line.
set(TAU_REPL_PS_NO_BOM "try { [Console]::InputEncoding = New-Object System.Text.UTF8Encoding $false } catch {}; $OutputEncoding = New-Object System.Text.UTF8Encoding $false;")

# The end of every such block: on Windows a program that crashed or aborted
# exits with a negative status (an NTSTATUS such as 0xC0000409), which
# PowerShell does not pass on, so the block prints TAU_REPL_ABNORMAL_END as the
# recorder of the sh launcher TAU_RUN does.
set(TAU_REPL_PS_ABNORMAL_END "if ($LASTEXITCODE -lt 0) { Write-Output ('${TAU_REPL_ABNORMAL_END} (exit status ' + $LASTEXITCODE + ')') }")

# Case strings escape quotes and dollar signs for `bash -c "..."` (`\"`,
# `\$`, as a capture `$c` needs). A direct argv must see them bare, or Tau
# parses `file(\"` as a backslash.
function(tau_repl_unescape_quotes out cmd)
	string(REPLACE "\\\"" "\"" _cmd "${cmd}")
	string(REPLACE "\\$" "$" _cmd "${_cmd}")
	set(${out} "${_cmd}" PARENT_SCOPE)
endfunction()

# The host picks the shell of a case: a Windows target built on Linux runs its
# cases through bash and TAU_RUN, so the emulator starts tau.exe.

# add_repl_test(<name> <cmd> <regex> [FLAGS <arg>...] [NO_TRACE]
#     [ENV <VAR=value>...] [TIMEOUT <sec>] [FAIL_REGEX <re>] [NO_FAIL_REGEX]
#     [REQUIRES ltlsynt|hostfs|<ba-id> ...])
#
# Runs `tau <flags> -e "<cmd>"` at the default severity. At trace severity a
# build that enables a channel of src/logging.h prints trace lines such as
# `f/result: T`, which a pass regex can match. NO_TRACE is accepted and
# changes nothing.
function(add_repl_test test_name test_cmd test_regex)
	cmake_parse_arguments(PARSE_ARGV 3 _tau "NO_TRACE;${TAU_REPL_CHECK_OPTIONS}"
		"${TAU_REPL_CHECK_ONE_VALUE}" "FLAGS;${TAU_REPL_CHECK_MULTI_VALUE}")
	tau_repl_gate_case("test_repl-${test_name}" test_cmd)
	if(CMAKE_HOST_WIN32)
		tau_repl_unescape_quotes(_cmd "${test_cmd}")
		add_test(NAME "test_repl-${test_name}"
			COMMAND ${TAU_LAUNCHER} ${_tau_FLAGS} -e "${_cmd}")
	else()
		string(JOIN " " _line "${TAU_RUN}" ${_tau_FLAGS} -e "\"${test_cmd}\"")
		add_test(NAME "test_repl-${test_name}" COMMAND ${TAU_REPL_BASH} -c "${_line}")
	endif()
	tau_repl_check_case("test_repl-${test_name}" "${test_regex}")
endfunction()

# `test_cmd` asks a bitvector question that neither the bits nor cvc5 decide
# within the second set by --bv-solve-timeout: the command gives no answer,
# names that limit, and says UNKNOWN nowhere.
function(add_repl_budget_test test_name test_cmd)
	add_repl_test(${test_name} "${test_cmd}"
		"bitvector time limit reached [(]bv-solve-timeout, 1 s[)]"
		FLAGS --bv-solve-timeout 1 NO_TRACE
		FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN" TIMEOUT 120)
endfunction()

# Sets <out> to <text> with the \xHH and \NNN escapes of printf replaced by
# the characters they name, for a host whose shell has no printf.
function(tau_repl_printf_escapes out text)
	while("${text}" MATCHES "\\\\x([0-9a-fA-F][0-9a-fA-F])")
		math(EXPR _code "0x${CMAKE_MATCH_1}")
		string(ASCII ${_code} _char)
		string(REPLACE "\\x${CMAKE_MATCH_1}" "${_char}" text "${text}")
	endwhile()
	while("${text}" MATCHES "\\\\([0-7])([0-7])([0-7])")
		math(EXPR _code
			"${CMAKE_MATCH_1} * 64 + ${CMAKE_MATCH_2} * 8 + ${CMAKE_MATCH_3}")
		string(ASCII ${_code} _char)
		string(REPLACE "\\${CMAKE_MATCH_1}${CMAKE_MATCH_2}${CMAKE_MATCH_3}"
			"${_char}" text "${text}")
	endwhile()
	set(${out} "${text}" PARENT_SCOPE)
endfunction()

# add_multiline_repl_test(<name> <regex> <line1> [<line2> ...]
#     [STDIN <payload>] [FLAGS <arg>...] [NO_X] [X_FIRST]
#     [ENV <VAR=value>...] [TIMEOUT <sec>] [FAIL_REGEX <re>] [NO_FAIL_REGEX]
#     [REQUIRES ltlsynt|hostfs|<ba-id> ...])
#
# Pipes each line argument into `tau <flags> -X` as one REPL line, then a
# trailing `q`, so a later line sees the effect of an earlier one. A case
# that needs its exact stdin bytes passes STDIN instead of lines: the bytes
# tau reads, where \n, \xHH and \NNN stand for a newline and a byte and
# every other character, % included, is itself. NO_X drops the legacy-REPL
# `-X` for a case that reads a spec from stdin, and X_FIRST puts `-X` before
# the flags.
function(add_multiline_repl_test test_name test_regex)
	cmake_parse_arguments(PARSE_ARGV 2 _tau "NO_X;X_FIRST;${TAU_REPL_CHECK_OPTIONS}"
		"STDIN;${TAU_REPL_CHECK_ONE_VALUE}" "FLAGS;${TAU_REPL_CHECK_MULTI_VALUE}")
	if(_tau_STDIN)
		set(_payload "${_tau_STDIN}")
	else()
		string(REPLACE ";" "\\n" _payload "${_tau_UNPARSED_ARGUMENTS}\\nq\\n")
		set(_tau_UNPARSED_ARGUMENTS "")
	endif()
	# Only these three escapes read the same in printf and in the PowerShell
	# branch below.
	string(REGEX REPLACE "\\\\(n|x[0-9a-fA-F][0-9a-fA-F]|[0-7][0-7][0-7])" ""
		_unescaped "${_payload}")
	if(_unescaped MATCHES "\\\\")
		message(FATAL_ERROR "test_repl-${test_name}: the payload holds an "
			"escape other than \\n, \\xHH and \\NNN")
	endif()
	tau_repl_gate_case("test_repl-${test_name}" _payload)
	set(_args ${_tau_FLAGS})
	if(NOT _tau_NO_X)
		if(_tau_X_FIRST)
			list(PREPEND _args -X)
		else()
			list(APPEND _args -X)
		endif()
	endif()
	if(CMAKE_HOST_WIN32)
		# A limit is for tau: the start of PowerShell comes on top of it, so the limit is raised by 60 seconds.
		if(_tau_TIMEOUT)
			math(EXPR _tau_TIMEOUT "${_tau_TIMEOUT} + 60")
		endif()
		# PowerShell needs real newlines. It doubles a single quote inside a
		# single-quoted string.
		string(REPLACE "\\n" "\n" _ps_stdin "${_payload}")
		tau_repl_printf_escapes(_ps_stdin "${_ps_stdin}")
		string(REPLACE "'" "''" _ps_stdin "${_ps_stdin}")
		string(JOIN " " _ps_args ${_args})
		add_test(NAME "test_repl-${test_name}"
			COMMAND powershell -NoProfile -Command
				"& { ${TAU_REPL_PS_NO_BOM} '${_ps_stdin}' | & '${TAU_LAUNCHER}' ${_ps_args}; ${TAU_REPL_PS_ABNORMAL_END} }")
	else()
		# The payload travels as printf's format inside single quotes: a %
		# is written %%, and a single quote closes the quotes, writes one as
		# \' and opens them again. A case writes a plain quote and never this
		# escape, which PowerShell above would hand to tau as it is.
		string(REPLACE "%" "%%" _sh_payload "${_payload}")
		string(REPLACE "'" "'\\''" _sh_payload "${_sh_payload}")
		string(JOIN " " _line "printf '${_sh_payload}' |" "${TAU_RUN}" ${_args})
		add_test(NAME "test_repl-${test_name}" COMMAND ${TAU_REPL_BASH} -c "${_line}")
	endif()
	tau_repl_check_case("test_repl-${test_name}" "${test_regex}")
endfunction()

# add_raw_repl_test(<name> <command> <regex> [SPEC <file>] [ENV <VAR=value>...]
#     [TIMEOUT <sec>] [FAIL_REGEX <re>] [NO_FAIL_REGEX]
#     [REQUIRES ltlsynt|hostfs|<ba-id> ...])
#
# Runs `bash -c "<command>"`, for a case whose command line is not the shape
# the other helpers build. An empty <regex> sets no pass pattern. SPEC names
# the specification file the command hands to tau, whose text the pack check
# reads besides the command line. POSIX only.
function(add_raw_repl_test test_name command test_regex)
	cmake_parse_arguments(PARSE_ARGV 3 _tau "${TAU_REPL_CHECK_OPTIONS}"
		"SPEC;${TAU_REPL_CHECK_ONE_VALUE}" "${TAU_REPL_CHECK_MULTI_VALUE}")
	set(_gate "${command}")
	if(_tau_SPEC)
		file(READ "${_tau_SPEC}" _spec_text)
		string(APPEND _gate " ${_spec_text}")
	endif()
	tau_repl_gate_case("test_repl-${test_name}" _gate)
	add_test(NAME "test_repl-${test_name}" COMMAND ${TAU_REPL_BASH} -c "${command}")
	tau_repl_check_case("test_repl-${test_name}" "${test_regex}")
endfunction()

# add_env_error_test(<name> <VAR=value> [REQUIRES <ba-id> ...])
#
# A bad value of an option variable is an error: tau prints it and exits
# with 1 before it runs a command. The error names the variable. POSIX only.
function(add_env_error_test test_name env)
	string(FIND "${env}" "=" _eq)
	string(SUBSTRING "${env}" 0 ${_eq} _var)
	add_raw_repl_test(${test_name}
		"out=$(${TAU_RUN} -e 'get time-limit' 2>&1); echo \"exit=$? $out\""
		"exit=1 .*The option does not take the value of the environment variable \\(name=${_var} option=[a-z0-9-]+ value="
		NO_FAIL_REGEX ENV ${env} ${ARGN})
endfunction()
