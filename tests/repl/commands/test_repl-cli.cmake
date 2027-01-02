#
# CLI entry points of the tau executable (src/main.cpp)
#
# Coverage-driven additions (2026-08-01). main.cpp measured 50.7% line coverage,
# the lowest of any file in src/. Every pre-existing repl test invokes
# `tau -e "<command>"`, so main() itself was well covered up to the point where
# it dispatches on `-e`, and three whole branches below that never ran:
#
#   * `--version` (main.cpp:163),
#   * the interactive REPL path -- welcome() and repl::run() (main.cpp:206-217),
#     which add_multiline_repl_test drives by piping commands in on stdin,
#   * the specification-file path (main.cpp:181-186) and with it the whole of
#     run_tau_spec() (main.cpp:73-134), roughly 60 uncovered lines including
#     reading a spec from "-" (stdin) and the --quit termination branch.
#

include(add_repl_test)

# --- --version ---------------------------------------------------------------
# The `version` REPL command is already covered by test_repl-version_cmd; this
# is the distinct CLI flag, handled before the REPL is ever constructed.
add_raw_repl_test(cli-version_flag
	"${TAU_RUN} --version"
	"Tau Language Framework")

add_raw_repl_test(cli-version_flag_short
	"${TAU_RUN} -v"
	"Tau Language Framework")

# --- interactive REPL --------------------------------------------------------
# Piping a command plus `q` on stdin drives the interactive loop rather than the
# -e one-shot path, so welcome() and repl::run() execute. -X selects the legacy
# terminal REPL, which is the branch that works without a tty.
add_multiline_repl_test(cli-interactive_quit
	"Welcome to the Tau Language Framework" NO_FAIL_REGEX STDIN "q\\n")

# The output of `version` starts a line; the welcome banner names the
# framework mid-line, so it does not pass the case.
add_multiline_repl_test(cli-interactive_command
	"(^|\n)Tau Language Framework version[^\n]*\nalgebras: "
	STDIN "version\\nq\\n")

# Issue 16: a line that leaves the input incomplete shows "...> " before the
# next one, in the legacy REPL (-X) and in the FTXUI REPL, so a REPL waiting
# for more input is visible as such.
add_multiline_repl_test(cli-issue16_continuation_prompt_legacy
	"\\.\\.\\.>[^ ]* = n.*test\\(n\\) := \\(n = 0 -> 1 = n\\)"
	STDIN "test(n) := (n=0) -> 1\\n= n\\nq\\n")
add_multiline_repl_test(cli-issue16_continuation_prompt_ftxui
	"\\.\\.\\.>[^ ]* = n.*test\\(n\\) := \\(n = 0 -> 1 = n\\)"
	STDIN "test(n) := (n=0) -> 1\\n= n\\nq\\n" NO_X)
# A line that is refused at its first character continues nothing: the text
# before it ended too early, and the line is a command of its own, which may
# take further lines.
add_multiline_repl_test(cli-line_behind_an_unfinished_text_is_a_command
	"Unexpected end of file at 1:18 .*%1: T"
	NO_FAIL_REGEX STDIN "i1 := in file(\"p\"\\nsat T\\nq\\n")
add_multiline_repl_test(cli-lines_behind_an_unfinished_text_are_a_command
	"Unexpected end of file at 1:18 .*%1: F"
	FAIL_REGEX "Unexpected end of file[^~]*Unexpected"
	STDIN "i1 := in file(\"p\"\\nsat T &&\\nF\\nq\\n" NO_X)
# After a history entry the prompt is "[ %1 ] tau> " (12 wide), so "...> " is
# indented by 7 to end where the prompt ends; a devel build adds "debug " to the
# prompt and 6 to the indent.
add_multiline_repl_test(cli-issue16_continuation_prompt_after_status
	"\n       (      )?[^ ]*\\.\\.\\.>[^ ]* = n"
	STDIN "x = 0\\ntest(n) := (n=0) -> 1\\n= n\\nq\\n")
# A wrong ternary must end with an error, so the REPL reads the next lines.
set(_issue102_example "set charvar off\\ni9:bv[8] := in console. oa:bv[8] := out console. oc:sbf := out console. run (oa[0] = { #x00 }:bv[8]) && (oa[t] = i9[t]) && (oc[t] = ((i9[t] = { #x2A }:bv[8]) ? 1 : oc[t-1]))\\nn { G o1[t]=1 } != 0\\nquit\\n")
add_multiline_repl_test(cli-issue102_example_legacy
	"Unexpected '='.*%1[^ ]*: T.*Quit\\."
	STDIN "${_issue102_example}" FAIL_REGEX "\\.\\.\\.>" REQUIRES bv)
add_multiline_repl_test(cli-issue102_example_ftxui
	"Unexpected '='.*%1[^ ]*: T.*Quit\\."
	STDIN "${_issue102_example}" NO_X FAIL_REGEX "\\.\\.\\.>" REQUIRES bv)
add_multiline_repl_test(cli-issue102_formula_conditional
	"%1[^ ]*: [^\n]*(a = 0[^\n]*d = 0|d = 0[^\n]*a = 0).*Quit\\."
	STDIN "n (a = 0) && ((b = { #x2A }:bv[8]) ? c = 1 : d = 0)\\nquit\\n"
	FAIL_REGEX "\\.\\.\\.>|${TAU_REPL_DEFAULT_FAIL_REGEX}" REQUIRES bv)
# The ':' of a type is not the ':' of the conditional, also with spaces.
add_multiline_repl_test(cli-conditional_with_a_spaced_type_in_a_branch
	"%1[^ ]*: [^\n]*(c:sbf[^\n]*d = 0|d = 0[^\n]*c:sbf).*Quit\\."
	STDIN "n (a = 0) && ((b = { #x2A }:bv[8]) ? c : sbf = 1 : d = 0)\\nquit\\n"
	FAIL_REGEX "\\.\\.\\.>|${TAU_REPL_DEFAULT_FAIL_REGEX}" REQUIRES bv)

# The parser reads a NUL byte as the end of the input: a line holding one is
# refused, naming where the byte is. tr drops the byte the REPL echoes, which
# would end the text the pattern is matched against. POSIX only: a PowerShell
# string cannot carry the byte.
add_raw_repl_test(cli-nul_byte_in_a_command
	"printf 'n x = 0\\000 && y = 0.\\nq\\n' | ${TAU_RUN} -X 2>&1 | tr -d '\\000'"
	"a command holds a NUL byte \\(line=1 col=8\\)" NO_FAIL_REGEX)
# its column counts characters: the `é` before it is one, not two bytes
add_raw_repl_test(cli-nul_byte_column_counts_characters
	"printf 'n \\303\\251\\000\\nq\\n' | ${TAU_RUN} -X 2>&1 | tr -d '\\000'"
	"a command holds a NUL byte \\(line=1 col=4\\)" NO_FAIL_REGEX TIMEOUT 60)

# --- specification file ------------------------------------------------------
# `-` reads the specification from stdin, which exercises run_tau_spec()'s
# stdin branch without needing a fixture file on disk. The spec's `i` stream
# defaults to the console, i.e. the same stdin, which is already at EOF; with
# --quit that is the graceful "No more inputs provided" termination rather than
# an interactive prompt loop.
add_multiline_repl_test(cli-spec_from_stdin
	"No more inputs provided|Terminating"
	NO_FAIL_REGEX STDIN "always o[t] = i[t].\\n" NO_X FLAGS "-" "-q")

# A line that starts with `&&` continues the formula of the line before it,
# also across a blank line and a comment-only line between them.
add_multiline_repl_test(cli-spec_continuation_after_blank_line
	"No more inputs provided"
	FAIL_REGEX "Error|Unexpected|Multiple main"
	STDIN "always o1[t] = i[t]\\n\\n# gap\\n&& always o2[t] = i[t].\\n"
	NO_X FLAGS "-" "-q" TIMEOUT 120)

# Two statements, each with its '.', are one specification: both hold at every
# step. With no '.' after the first there is none.
add_multiline_repl_test(cli-spec_of_two_statements
	"o1\\[0\\] *:= T[\r\n].*o2\\[0\\] *:= F[\r\n]"
	FAIL_REGEX "Error|Unexpected|Multiple main"
	STDIN "always o1[t] = 1.\\nalways o2[t] = 0.\\n"
	NO_X FLAGS "-" "-q" TIMEOUT 120)
add_multiline_repl_test(cli-spec_statement_without_its_dot
	"Multiple main formulas.*ends with a '\\.'"
	NO_FAIL_REGEX STDIN "always o1[t] = 1\\nalways o2[t] = 0.\\n"
	NO_X FLAGS "-" "-q" TIMEOUT 120)
# One overflow mode for all statements: a directive between two of them that
# changes the mode is refused and nothing runs; one that repeats it is not.
add_multiline_repl_test(cli-spec_statements_under_two_overflow_modes
	"read under one overflow mode"
	FAIL_REGEX "Execution step|o1\\[0\\]"
	STDIN "overflow on.\\nalways o1[t]:bv[8] = {5}:bv[8].\\noverflow off.\\nalways o2[t]:bv[8] = {2}:bv[8].\\n"
	NO_X FLAGS "-" "-q" TIMEOUT 120 REQUIRES bv)
add_multiline_repl_test(cli-spec_statements_overflow_mode_repeated
	"o1\\[0\\] *:= 5[\r\n].*o2\\[0\\] *:= 2[\r\n]"
	FAIL_REGEX "Error|one overflow mode"
	STDIN "overflow off.\\nalways o1[t]:bv[8] = {5}:bv[8].\\noverflow off.\\nalways o2[t]:bv[8] = {2}:bv[8].\\n"
	NO_X FLAGS "-" "-q" TIMEOUT 120 REQUIRES bv)

# An empty specification on stdin returns success early (main.cpp:94) without
# constructing an interpreter at all.
add_raw_repl_test(cli-empty_spec_from_stdin
	"printf '' | ${TAU_RUN} - -q"
	"")

# A specification file that does not exist is rejected by the CLI ARGUMENT
# PARSER, before main() ever calls run_tau_spec. main.cpp:88's own
# "Cannot open file" branch is therefore unreachable for a plainly missing path
# (it would need a file that vanishes or becomes unreadable between
# parse_args() and the open), so it stays uncovered by design.
add_raw_repl_test(cli-missing_spec_file
	"${TAU_RUN} definitely_absent_spec.tau"
	"Invalid command, or no such file or URL" NO_FAIL_REGEX)

# --- a real specification file ----------------------------------------------
# Runs run_tau_spec() end to end: read the file, build an interpreter, step, and
# terminate via --quit when the console input stream is exhausted.
# A wasm module reaches host files through the CLI's node NODEFS mount
# (src/tau_stdin_node.pre.js); REQUIRES hostfs registers disabled where it does
# not exist instead of dropping the name.
add_raw_repl_test(cli-spec_file
	"printf 'G(o[t] = i[t]).\\n' > cli_spec_fixture.tau && ${TAU_RUN} cli_spec_fixture.tau -q < /dev/null; r=$?; rm -f cli_spec_fixture.tau; exit $r"
	"No more inputs provided" NO_FAIL_REGEX REQUIRES hostfs)

# The eight-bit complement of 255 is zero. This value contains every
# program, so the file can run and must write two.
add_raw_repl_test(cli-spec_file_function_called_in_a_value
	"printf \"f(x:bv[8]) := x'.\\n{ f({255}:bv[8]) = 0 }:tau != 0 && G (o1[t]:bv[2] = {2}:bv[2]).\\n\" > cli_value_call.tau && ${TAU_RUN} cli_value_call.tau -q < /dev/null; r=$?; rm -f cli_value_call.tau; exit $r"
	"o1\\[0\\] *:= 2" FAIL_REGEX "Error|Incompatible type" REQUIRES hostfs bv)

# The file defines `A` as `sbf`. The specification that is printed names the stream with the type `sbf`, not with `A`.
add_raw_repl_test(cli-spec_file_alias_in_a_tau_input
	"printf 'type A = sbf.\\nG (o1[t]:tau = i1[t]:tau).\\n' > cli_value_type.tau && printf 'G o2[t]:A = 0\\nq\\n' | ${TAU_RUN} cli_value_type.tau -q; r=$?; rm -f cli_value_type.tau; exit $r"
	"o1\\[0\\](:tau)? +:= [^\n]*o2\\[t\\]:sbf = 0"
	FAIL_REGEX "Error|failed to parse|unknown type" REQUIRES hostfs ltlsynt)

# A failed write ends the run even with more input buffered. With -q the
# normal end-of-input message belongs to a successful run only.
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND NOT EMSCRIPTEN)
	add_raw_repl_test(cli-quit_on_failed_write
		"printf 'o1:tau := out file(\"/dev/full\").\\nalways o1[t] = i1[t]:tau.\\n' > cli_failed_write.tau && printf 'T.\\nF.\\n' | ${TAU_RUN} -q cli_failed_write.tau 2>&1; r=$?; rm -f cli_failed_write.tau; echo status=$r"
		"failed to write to the output stream.*Execution stopped on a failed step.*status=1"
		FAIL_REGEX "No more inputs provided" REQUIRES hostfs)
endif()

# --- CLI argument ordering ---------------------------------------------------
# A boolean option takes an optional value such as on or off. A file placed
# after it must still reach the inputs and run, rather than being consumed as
# the flag's value and leaving the REPL open.
add_raw_repl_test(cli-option_before_file_runs_file
	"printf 'G(o[t] = i[t]).\\n' > cli_order_fixture.tau && echo q | ${TAU_RUN} -q cli_order_fixture.tau; r=$?; rm -f cli_order_fixture.tau; exit $r"
	"Execution step: 0" FAIL_REGEX "Welcome to the Tau Language Framework"
	REQUIRES hostfs)

# --- spec file WITHOUT --quit ------------------------------------------------
# run_loop() prints "Press ENTER to continue" only for a step that needs no
# input, so the fixture below has none. At EOF the getline fails and the loop
# breaks on the eof/fail guard.
# Same REQUIRES hostfs gate as cli-spec_file above.
add_raw_repl_test(cli-spec_file_no_quit
	"printf 'G(o[t] = 0).\\n' > cli_noquit_fixture.tau && ${TAU_RUN} cli_noquit_fixture.tau < /dev/null; r=$?; rm -f cli_noquit_fixture.tau; exit $r"
	"Press ENTER to continue" NO_FAIL_REGEX REQUIRES hostfs)

# With inputs from files alone the run goes on by itself to the next step that reads
# a row: steps 3, 4 and 7, 8 read none, and step 9 has no row.
add_raw_repl_test(cli-files_alone_go_on_to_the_next_row
	"printf '0\\n0\\n1\\n0\\n1\\n0\\n1\\n0\\n' > cli_rows.in && printf 'a : bv[1] := in file(\"cli_rows.in\").\\ns : bv[2] := out console.\\n(always ((s[t] = 0 && a[t+1] = 1) ? s[t+1] = {1} : s[t] = 0 ? s[t+1] = 0 : s[t] = {2} ? s[t+1] = 0 : s[t+1] = {2})) && s[0] = 0.\\n' > cli_rows.tau && ${TAU_RUN} cli_rows.tau < /dev/null; r=$?; rm -f cli_rows.tau cli_rows.in; exit $r"
	"s\\[2\\] := [{ ]*1.*s\\[3\\] := 2.*s\\[4\\] := 0.*s\\[5\\] := 0.*s\\[6\\] := [{ ]*1.*s\\[7\\] := 2.*s\\[8\\] := 0"
	FAIL_REGEX "No input provided|s\\[9\\]" REQUIRES hostfs bv)

# q or quit typed for a value ends the run of a file, as at the prompt, but where the
# type reads the word as a value: for sbf q is a variable, and `quit.` ends the run.
foreach(_word "q" "quit")
	add_raw_repl_test(cli-${_word}_for_a_number_ends_the_run_of_a_file
		"printf 'i1 : bv[1] := in console.\\nG (o1[t]:bv[1] = i1[t]:bv[1]).\\n' > cli_${_word}.tau && printf '0\\n${_word}\\n0\\n' | ${TAU_RUN} cli_${_word}.tau; r=$?; rm -f cli_${_word}.tau; exit $r"
		"o1\\[0\\] := 0" FAIL_REGEX "Syntax Error|failed to parse|o1\\[1\\]"
		REQUIRES hostfs bv)
	# A tuple has one prompt. A bare quit there ends the run before
	# decoding any member or asking for the valid row that follows.
	add_raw_repl_test(cli-${_word}_for_a_tuple_ends_the_run_of_a_file
		"printf 'type Point = {a: sbf, b: sbf}.\\ni:Point := in console.\\no:Point := out console.\\nalways o[t] = i[t].\\n' > cli_tuple_${_word}.tau && printf '${_word}\\n{ a: \"1\", b: \"0\" }\\n' | ${TAU_RUN} cli_tuple_${_word}.tau; r=$?; rm -f cli_tuple_${_word}.tau; exit $r"
		"i\\[0\\] *:= ${_word}" FAIL_REGEX "tuple value|i\\[0\\].*i\\[0\\]|o\\[0\\] *:="
		REQUIRES hostfs)
endforeach()
add_raw_repl_test(cli-quit_for_a_set_ends_the_run_of_a_file
	"printf 'i1 : sbf := in console.\\nG (o1[t]:sbf = i1[t]:sbf).\\n' > cli_set.tau && printf 'q\\nquit.\\n0\\n' | ${TAU_RUN} cli_set.tau; r=$?; rm -f cli_set.tau; exit $r"
	"o1\\[0\\] := q" FAIL_REGEX "Syntax Error|failed to parse|o1\\[1\\]"
	REQUIRES hostfs)

# The streams of a constant of type tau are the streams of its command and
# of the session (one namespace, one type per stream). o1:tau in the constant below and
# o1:sbf in the formula around it give one stream two types in the text of
# one specification, a type error of its typing (command_stream_types), and
# the specification does not run.
set(_cli_tau_refused "Incompatible type information[^\n]*(:sbf[^\n]*:tau|:tau[^\n]*:sbf)")
set(_cli_tau_not_refused "Updated specification|in the update|Assertion|Aborted")
add_raw_repl_test(cli-spec_file_tau_constant_annotated_with_another_type
	"printf 'always (o1[t]:sbf = 0 && u[t] = { always o1[t]:tau = 1 }:tau).\\n' > cli_tau_const_annotated.tau && printf '\\n\\nq\\n' | ${TAU_RUN} cli_tau_const_annotated.tau; r=$?; rm -f cli_tau_const_annotated.tau; echo rc=$r"
	"${_cli_tau_refused}" FAIL_REGEX "${_cli_tau_not_refused}"
	TIMEOUT 120 REQUIRES hostfs)
# A stream the constant names
# without a type takes the type of the formula around it or of the session:
# beside a declaration of o1, and without one, where the formula types o1
# as sbf and the constant's body is typed with it before the constant is
# read (also, the file run builds the specification more than once, and the
# later builds read the constant with the type the first one recorded for
# o1). The constant's o1 is the run's sbf o1 and the update is applied.
foreach(_case
	"untyped|always (o1[t]:sbf = 0 && u[t] = { always o1[t] = 1 }:tau)."
	"beside_a_declaration|o1 : sbf := out console.\\nalways (o1[t] = 0 && u[t] = { always o1[t] = 1 }:tau).")
	string(FIND "${_case}" "|" _bar)
	string(SUBSTRING "${_case}" 0 ${_bar} _name)
	math(EXPR _bar "${_bar} + 1")
	string(SUBSTRING "${_case}" ${_bar} -1 _spec)
	add_raw_repl_test(cli-spec_file_tau_constant_takes_the_session_type_${_name}
		"printf '${_spec}\\n' > cli_tau_const_${_name}.tau && printf '\\n\\nq\\n' | ${TAU_RUN} cli_tau_const_${_name}.tau; r=$?; rm -f cli_tau_const_${_name}.tau; echo rc=$r"
		"Updated specification" FAIL_REGEX "another type than the run|Incompatible type information|Assertion|Aborted"
		TIMEOUT 120 REQUIRES hostfs)
endforeach()
# The formula's own o1,
# written without a type, is the sbf stream the constant annotates: the
# formula is typed with the constant's body, the run's o1 is sbf, and the
# update is applied.
add_raw_repl_test(cli-spec_file_formula_stream_takes_the_constant_type
	"printf 'always (o1[t] = 0 && u[t] = { always o1[t]:sbf = 1 }:tau).\\n' > cli_tau_formula_typed.tau && printf '\\n\\nq\\n' | ${TAU_RUN} cli_tau_formula_typed.tau; r=$?; rm -f cli_tau_formula_typed.tau; echo rc=$r"
	"Updated specification" FAIL_REGEX "in the update|another type than the run|Incompatible type information|Assertion|Aborted"
	TIMEOUT 120 REQUIRES hostfs)
add_raw_repl_test(cli-spec_file_tau_constant_of_the_run_type_applied
	"printf 'always (o1[t]:sbf = 0 && u[t] = { always o1[t]:sbf = 1 }:tau).\\n' > cli_tau_const_applied.tau && printf '\\n\\nq\\n' | ${TAU_RUN} cli_tau_const_applied.tau; r=$?; rm -f cli_tau_const_applied.tau; echo rc=$r"
	"Updated specification" FAIL_REGEX "another type than the run|Incompatible type information|Assertion|Aborted"
	TIMEOUT 120 REQUIRES hostfs)

# An absolute output path that does not exist yet reaches the host, even when
# its directory, as /tmp, also exists in the wasm CLI's own filesystem.
add_raw_repl_test(cli-absolute_output_path_reaches_host
	"f=/tmp/tau_cli_out_$$.tau; rm -f \"$f\"; ${TAU_RUN} import-tlsf ${CMAKE_SOURCE_DIR}/tests/syntcomp/arbiter2_assumed.tlsf -o \"$f\" && grep -q 'out console' \"$f\" && echo WRITTEN_ON_HOST; r=$?; rm -f \"$f\"; exit $r"
	"WRITTEN_ON_HOST" NO_FAIL_REGEX REQUIRES hostfs)

# A type can be used in a statement before the statement that declares it.
add_raw_repl_test(cli-type_used_before_declaration
	"cd ${CMAKE_SOURCE_DIR}/tests/integration/test_files && ${TAU_RUN} type_used_before_declaration.tau -q < /dev/null"
	"o\\[0\\] := \\{ 1 \\}" REQUIRES hostfs bv)
add_raw_repl_test(cli-member_type_declared_later
	"cd ${CMAKE_SOURCE_DIR}/tests/integration/test_files && ${TAU_RUN} member_type_declared_later.tau -q < /dev/null"
	"n\\[0\\] := \\{ pitch: \"\\{ 1 \\}\" \\}" REQUIRES hostfs bv)

# A value the stream cannot give is an error of the run, not the end of its
# input.
add_raw_repl_test(cli-stream_file_bad_value_fails
	"printf 'xyz\\n' > cli_bad_in.txt && printf 'i1 : bv[8] := in file(\"cli_bad_in.txt\").\\no1 : bv[8] := out console.\\nalways o1[t] = i1[t].\\n' > cli_bad_in.tau && ${TAU_RUN} cli_bad_in.tau -q < /dev/null; r=$?; rm -f cli_bad_in.txt cli_bad_in.tau; echo rc=$r"
	"failed to parse the input value[^~]*rc=1" NO_FAIL_REGEX REQUIRES hostfs)

# The same holds for a run of the REPL, where no prompt can ask a file for
# the value again: the error is printed, and --error-quits exits with 1.
add_raw_repl_test(cli-repl_run_file_bad_value_fails
	"printf '5\\nxyz\\n7\\n' > cli_bad_in2.txt && printf 'i1 : bv[8] := in file(\"cli_bad_in2.txt\").\\no1 : bv[8] := out console.\\nrun 3 steps always o1[t] = i1[t]\\nquit\\n' | ${TAU_RUN} -X --error-quits; r=$?; rm -f cli_bad_in2.txt; echo rc=$r"
	"failed to parse the input value[^~]*rc=1" NO_FAIL_REGEX REQUIRES hostfs)
# Also when a console value was asked in the same step: the bad row is the
# file's, so the console value is not asked again. It was, and the file's
# next row was read in place of the bad one: o1[0] := 7, rc=0.
add_raw_repl_test(cli-repl_run_file_bad_value_beside_a_console_input_fails
	"printf 'bad\\n2\\n' > cli_bad_in3.txt && printf 'i2 : bv[8] := in file(\"cli_bad_in3.txt\").\\nrun 2 steps always o1[t]:bv[8] = i1[t]:bv[8] + i2[t]:bv[8]\\n5\\n5\\nquit\\n' | ${TAU_RUN} -X --error-quits; r=$?; rm -f cli_bad_in3.txt; echo rc=$r"
	"failed to parse the input value[^~]*rc=1" FAIL_REGEX "o1\\[0\\] := " REQUIRES hostfs bv)

# A file holds a value that reads back as an input, whatever the console shows.
add_raw_repl_test(cli-highlighting_stays_out_of_output_files
	"printf 'F.\\n' > cli_hl_in.txt && printf 'i1 : tau := in file(\"cli_hl_in.txt\").\\no1 : tau := out file(\"cli_hl_out.txt\").\\nalways o1[t] = i1[t].\\n' > cli_hl.tau && ${TAU_RUN} --highlighting on cli_hl.tau -q < /dev/null > /dev/null 2>&1; cat -v cli_hl_out.txt; rm -f cli_hl_in.txt cli_hl_out.txt cli_hl.tau"
	"^F" FAIL_REGEX "\\^\\[" REQUIRES hostfs)

# A tau value is one row of an output file, whatever the console indents:
# a reader of the file takes each line for one value.
add_raw_repl_test(cli-indenting_stays_out_of_output_files
	"printf 'o1 : tau := out file(\"cli_ind_out.txt\").\\nalways o1[t] = { always (o2[t] = 0 && o3[t] = 0) }:tau.\\n' > cli_ind.tau && ${TAU_RUN} --indenting true cli_ind.tau -q < /dev/null > /dev/null 2>&1; echo rows=$(wc -l < cli_ind_out.txt); rm -f cli_ind_out.txt cli_ind.tau"
	"rows= *1[^0-9]" REQUIRES hostfs)

# A run that cannot start leaves its output file as it was, and the one file
# cannot be both streams.
add_raw_repl_test(cli-missing_input_keeps_output_file
	"echo keep > cli_keep.txt && printf 'i1 : bv[8] := in file(\"cli_absent.txt\").\\no1 : bv[8] := out file(\"cli_keep.txt\").\\nalways o1[t] = i1[t].\\n' > cli_keep.tau && ${TAU_RUN} cli_keep.tau -q < /dev/null; cat cli_keep.txt; rm -f cli_keep.txt cli_keep.tau"
	"failed to open file[^~]*keep" NO_FAIL_REGEX REQUIRES hostfs)
add_raw_repl_test(cli-input_and_output_on_one_file_refused
	"echo 1 > cli_io.txt && printf 'i1 : bv[8] := in file(\"cli_io.txt\").\\no1 : bv[8] := out file(\"./cli_io.txt\").\\nalways o1[t] = i1[t].\\n' > cli_io.tau && ${TAU_RUN} cli_io.tau -q < /dev/null; cat cli_io.txt; rm -f cli_io.txt cli_io.tau"
	"an input and an output stream name the same file[^~]*1" NO_FAIL_REGEX REQUIRES hostfs)
# An update that adds an input and an output on one file is refused, and
# the file keeps its contents: the check reads the update's own inputs, not
# only the run's.
add_raw_repl_test(cli-update_input_and_output_on_one_file_refused
	"printf 'keep me\\n' > cli_upd_io.txt && printf 'i5 : bv[8] := in file(\"cli_upd_io.txt\").\\no5 : bv[8] := out file(\"cli_upd_io.txt\").\\nrun 2 steps always u[t] = i1[t]\\nalways (o5[t]:bv[8] = i5[t]:bv[8])\\nF\\nq\\n' | ${TAU_RUN} -X; echo kept=$(cat cli_upd_io.txt); rm -f cli_upd_io.txt"
	"an input and an output stream name the same file[^~]*the update cannot be performed[^~]*kept=keep me" NO_FAIL_REGEX REQUIRES hostfs bv)
# The same for an update the data game plays: a U has no step-by-step
# continuation.
add_raw_repl_test(cli-update_by_data_game_input_and_output_on_one_file_refused
	"printf '1\\n0\\n1\\n' > cli_upd_io2.txt && printf 'i5 : sbf := in file(\"cli_upd_io2.txt\").\\no5 : sbf := out file(\"cli_upd_io2.txt\").\\nrun 3 steps always (u[t] = i1[t] && o1[t]:sbf = 0)\\n(o5[t]:sbf = i5[t]:sbf U o1[t]:sbf = 1)\\nF\\nF\\nq\\n' | ${TAU_RUN} -X; echo kept=$(cat cli_upd_io2.txt | tr '\\n' ' '); rm -f cli_upd_io2.txt"
	"an input and an output stream name the same file[^~]*kept=1 0 1" NO_FAIL_REGEX REQUIRES hostfs ltlsynt)
# A refused redeclaration of a stream changes nothing: the file input stays.
add_raw_repl_test(cli-refused_stream_redeclaration_keeps_the_stream
	"printf '1\\n' > cli_redecl.txt && printf 'i2 : bv[8] := in file(\"cli_redecl.txt\").\\ni2 : sbf := in console.\\nrun 1 steps always o2[t]:bv[8] = i2[t]:bv[8]\\nq\\n' | ${TAU_RUN} -X; rm -f cli_redecl.txt"
	"Incompatible type information[^~]*o2\\[0\\] := \\{ 1 \\}" FAIL_REGEX "i2\\[0\\] : " REQUIRES hostfs bv)

# A blank row is the end of an input file only when no value follows it; a
# CRLF file's rows end in "\r" on every platform.
add_raw_repl_test(cli-input_file_blank_row_before_a_value_fails
	"printf '1\\n\\n3\\n' > cli_blank.txt && printf 'i2 : bv[8] := in file(\"cli_blank.txt\").\\nrun 3 steps always o2[t]:bv[8] = i2[t]:bv[8]\\nquit\\n' | ${TAU_RUN} -X --error-quits; r=$?; rm -f cli_blank.txt; echo rc=$r"
	"blank row before a value[^~]*rc=1" FAIL_REGEX "o2\\[1\\] := " REQUIRES hostfs bv)
add_raw_repl_test(cli-input_file_trailing_blank_rows_end_the_input
	"printf '1\\n2\\n\\n \\n' > cli_blank2.txt && printf 'i2 : bv[8] := in file(\"cli_blank2.txt\").\\nrun 4 steps always o2[t]:bv[8] = i2[t]:bv[8]\\nquit\\n' | ${TAU_RUN} -X --error-quits; r=$?; rm -f cli_blank2.txt; echo rc=$r"
	"o2\\[1\\] := 2[^~]*rc=0" FAIL_REGEX "blank row|o2\\[2\\] := " REQUIRES hostfs bv)
add_raw_repl_test(cli-input_file_crlf_rows
	"printf '1\\r\\n0\\r\\n\\r\\n' > cli_crlf.txt && printf 'i1 : sbf := in file(\"cli_crlf.txt\").\\nrun 3 steps always o1[t]:sbf = i1[t]:sbf\\nquit\\n' | ${TAU_RUN} -X --error-quits; r=$?; rm -f cli_crlf.txt; echo rc=$r"
	"o1\\[0\\] := 1[^~]*o1\\[1\\] := 0[^~]*rc=0" FAIL_REGEX "Syntax Error" REQUIRES hostfs)

# The console reads stdin as a file input reads its rows: a CRLF text ends
# its rows in "\r", and a blank last row is the end of the input, not a value
# that fails to parse.
add_raw_repl_test(cli-console_input_crlf_rows
	"printf 'i1 : sbf := in console.\\no1 : sbf := out console.\\nalways o1[t] = i1[t].\\n' > cli_con_crlf.tau && printf '1\\r\\n0\\r\\n\\r\\n' | ${TAU_RUN} cli_con_crlf.tau -q; r=$?; rm -f cli_con_crlf.tau; echo rc=$r"
	"o1\\[0\\] := 1[^~]*o1\\[1\\] := 0[^~]*rc=0" FAIL_REGEX "failed to parse|Syntax Error|rc=[1-9]" REQUIRES hostfs)
# Control: the same rows with plain line ends give the same answer.
add_raw_repl_test(cli-console_input_lf_rows
	"printf 'i1 : sbf := in console.\\no1 : sbf := out console.\\nalways o1[t] = i1[t].\\n' > cli_con_lf.tau && printf '1\\n0\\n\\n' | ${TAU_RUN} cli_con_lf.tau -q; r=$?; rm -f cli_con_lf.tau; echo rc=$r"
	"o1\\[0\\] := 1[^~]*o1\\[1\\] := 0[^~]*rc=0" FAIL_REGEX "failed to parse|Syntax Error|rc=[1-9]" REQUIRES hostfs)

# The first row of an input file may start with a UTF-8 byte order mark, as
# the first line of stdin and a spec file may.
add_raw_repl_test(cli-input_file_utf8_bom_first_row
	"printf '\\357\\273\\2771\\n0\\n' > cli_bom.txt && printf 'i1 : sbf := in file(\"cli_bom.txt\").\\nrun 2 steps always o1[t]:sbf = i1[t]:sbf\\nquit\\n' | ${TAU_RUN} -X --error-quits; r=$?; rm -f cli_bom.txt; echo rc=$r"
	"o1\\[0\\] := 1[^~]*o1\\[1\\] := 0[^~]*rc=0" FAIL_REGEX "failed to parse|Syntax Error" REQUIRES hostfs)

# A row of a tau input file that holds an open formula is an error of the
# run, as on the console, not the end of its input.
add_raw_repl_test(cli-input_file_open_formula_fails
	"printf 'F\\nx = 0\\nT\\n' > cli_open.txt && printf 'i1 : tau := in file(\"cli_open.txt\").\\nrun 3 steps always o1[t]:tau = i1[t]:tau\\nquit\\n' | ${TAU_RUN} -X --error-quits; r=$?; rm -f cli_open.txt; echo rc=$r"
	"o1\\[0\\] := F[^~]*open Tau formula[^~]*name=i1[^~]*rc=1"
	FAIL_REGEX "o1\\[1\\] := " TIMEOUT 120 REQUIRES hostfs)
# The same value typed on the console is asked again, also when another
# diagnostic of the step names a file stream (here the type redeclarations
# of i2 read as the value): only the stream the read failed on decides.
add_raw_repl_test(cli-repl_run_console_open_formula_asked_again
	"printf '' > cli_open_empty.txt && printf 'i2:tau := in file(\"cli_open_empty.txt\").\\nrun 1 step always o[t]:tau = i[t]:tau.\\ntype i2={a:tau}. type i2={a:sbf}. x=0.\\nT.\\nq\\n' | ${TAU_RUN} -X --error-quits; r=$?; rm -f cli_open_empty.txt; echo rc=$r"
	"(must be closed|open Tau formula|failed to parse)[^~]*o\\[0\\] := T[^~]*rc=0"
	FAIL_REGEX "rc=1" TIMEOUT 120 REQUIRES hostfs)
# A console tuple value with an unknown key is asked again, whatever the key
# is named: the key `i2` names the file input i2, and the run was ended as if
# the file had failed; the key `other` is a control. The file's second row
# is never read.
foreach(_key i2 other)
	add_raw_repl_test(cli-repl_run_console_tuple_unknown_key_${_key}_asked_again
		"printf '1\\n0\\n' > cli_tuple_${_key}.txt && printf 'type Point = {a: sbf, b: sbf}.\\ni2:sbf := in file(\"cli_tuple_${_key}.txt\").\\ni:Point := in console.\\no:Point := out console.\\nrun 1 step o[0] = i[0] && o2[0]:sbf = i2[0].\\n{ a: \"1\", ${_key}: \"0\" }\\n{ a: \"1\", b: \"0\" }\\nq\\n' | ${TAU_RUN} -X --error-quits; r=$?; rm -f cli_tuple_${_key}.txt; echo rc=$r"
		"unknown key[^~]*o\\[0\\] *:= \\{ a: \"1\", b: \"0\" \\}[\r\n]+o2\\[0\\] := 1[\r\n][^~]*rc=0"
		FAIL_REGEX "rc=1" TIMEOUT 120 REQUIRES hostfs)
endforeach()

# Each row of an input file belongs to a step, the first one to step 0: step 1
# ignores i1, so its row is left out.
add_raw_repl_test(cli-file_row_skipped_with_the_step_that_ignores_it
	"printf '1\\n2\\n3\\n4\\n5\\n' > cli_row.txt; printf 'i1:bv[8] := in file(\"cli_row.txt\").\\no1:bv[8] := out console.\\nrun 4 steps G (([t != 1] -> o1[t]:bv[8] = i1[t]:bv[8]) && ([t = 1] -> o1[t]:bv[8] = 0))\\nquit\\n' | ${TAU_RUN}; rm -f cli_row.txt"
	"o1\\[0\\] := \\{ 1 \\}[^~]*o1\\[1\\] := 0[^~]*o1\\[2\\] := 3[^~]*o1\\[3\\] := 4" NO_FAIL_REGEX REQUIRES hostfs)

# The rows of a file belong to the same steps whatever the other inputs are: the
# sensor i1 has a row for each step from step 0 on, though the switch i2 is off until
# step 2 and no step before step 3 needs a value of i1.
set(_cli_sensor "printf '11\\n12\\n13\\n14\\n15\\n16\\n'")
set(_cli_switched "G ([t >= 1] -> (i2[t-1]:bv[1] = 1 -> o1[t]:bv[8] = i1[t]:bv[8])) && G ([t >= 1] -> (i2[t-1]:bv[1] = 0 -> o1[t]:bv[8] = {0}:bv[8]))")
add_raw_repl_test(cli-file_rows_stay_when_another_input_leaves_them_unread
	"${_cli_sensor} > cli_rows_a.txt; printf '0\\n0\\n1\\n1\\n1\\n1\\n' > cli_rows_b.txt; printf 'i1:bv[8] := in file(\"cli_rows_a.txt\").\\ni2:bv[1] := in file(\"cli_rows_b.txt\").\\no1:bv[8] := out console.\\nrun 5 steps ${_cli_switched}\\nquit\\n' | ${TAU_RUN}; rm -f cli_rows_a.txt cli_rows_b.txt"
	"o1\\[2\\] := 0[^~]*o1\\[3\\] := 14[^~]*o1\\[4\\] := 15" NO_FAIL_REGEX REQUIRES hostfs)
# The same beside a goal, where the states of the strategy say what a step reads.
add_raw_repl_test(cli-file_rows_stay_beside_a_goal
	"${_cli_sensor} > cli_rows_c.txt; printf '0\\n0\\n1\\n1\\n1\\n1\\n' > cli_rows_d.txt; printf 'i1:bv[8] := in file(\"cli_rows_c.txt\").\\ni2:bv[1] := in file(\"cli_rows_d.txt\").\\no1:bv[8] := out console.\\nrun 5 steps ${_cli_switched} && G F (o2[t]:bv[1] = 1)\\nquit\\n' | ${TAU_RUN}; rm -f cli_rows_c.txt cli_rows_d.txt"
	"o1\\[2\\] := 0[^~]*o1\\[3\\] := 14[^~]*o1\\[4\\] := 15" NO_FAIL_REGEX REQUIRES hostfs ltlsynt)
# So has a stream that an update brings: the switch goes on at step 4, and step 5 reads
# the sixth row.
add_raw_repl_test(cli-file_rows_of_a_stream_an_update_brings
	"${_cli_sensor} > cli_rows_e.txt; printf '0\\n0\\n0\\n0\\n1\\n1\\n' > cli_rows_f.txt; printf 'i1:bv[8] := in file(\"cli_rows_e.txt\").\\ni2:bv[1] := in file(\"cli_rows_f.txt\").\\no1:bv[8] := out console.\\nrun 6 steps G (u[t] = i0[t]:tau) && G (o3[t]:bv[1] = i2[t]:bv[1])\\nG (i2[t-1]:bv[1] = 1 -> o1[t]:bv[8] = i1[t]:bv[8]) && G (i2[t-1]:bv[1] = 0 -> o1[t]:bv[8] = {0}:bv[8])\\nF\\nF\\nF\\nF\\nF\\nquit\\n' | ${TAU_RUN}; rm -f cli_rows_e.txt cli_rows_f.txt"
	"o1\\[4\\] := 0[^~]*o1\\[5\\] := 16" NO_FAIL_REGEX REQUIRES hostfs)
# So does a step before the first read: at step 2 i1 is 7, not 5.
add_raw_repl_test(cli-file_first_read_at_a_later_step_takes_the_row_of_that_step
	"printf '5\\n6\\n7\\n8\\n' > cli_late.txt; printf 'i1:bv[8] := in file(\"cli_late.txt\").\\nrun 4 steps always ([t < 2] ? o1[t]:bv[8] = 0 : o1[t]:bv[8] = i1[t])\\nquit\\n' | ${TAU_RUN}; rm -f cli_late.txt"
	"o1\\[0\\] := 0[^~]*o1\\[1\\] := 0[^~]*o1\\[2\\] := 7[^~]*o1\\[3\\] := 8" NO_FAIL_REGEX REQUIRES hostfs bv)
# Two files stay side by side, whichever is read first: o1 is the difference
# of their rows, 10 at each step that reads both.
add_raw_repl_test(cli-two_files_stay_side_by_side
	"printf '1\\n2\\n3\\n4\\n' > cli_side_a.txt; printf '11\\n12\\n13\\n14\\n' > cli_side_b.txt; printf 'i1:bv[8] := in file(\"cli_side_a.txt\").\\ni2:bv[8] := in file(\"cli_side_b.txt\").\\nrun 4 steps always (o2[t]:bv[8] = i1[t] && ([t < 2] ? o1[t]:bv[8] = 0 : o1[t]:bv[8] = i2[t] - i1[t]))\\nquit\\n' | ${TAU_RUN}; rm -f cli_side_a.txt cli_side_b.txt"
	"o1\\[1\\] := 0[^~]*o1\\[2\\] := 10[^~]*o1\\[3\\] := 10" NO_FAIL_REGEX REQUIRES hostfs bv)
# And a stream an update brings in: it takes effect at step 2, with the row of
# step 2.
add_raw_repl_test(cli-file_an_update_brings_in_begins_at_its_step
	"printf 'F\\nalways o2[t]:bv[8] = i2[t]:bv[8]\\nF\\nF\\nF\\n' > cli_upd_u.txt; printf '10\\n11\\n12\\n13\\n14\\n' > cli_upd_i.txt; printf 'i0:tau := in file(\"cli_upd_u.txt\").\\ni2:bv[8] := in file(\"cli_upd_i.txt\").\\nrun 5 steps always (u[t] = i0[t] && o1[t]:bv[8] = 0)\\nquit\\n' | ${TAU_RUN}; rm -f cli_upd_u.txt cli_upd_i.txt"
	"o2\\[2\\] := 12[^~]*o2\\[3\\] := 13[^~]*o2\\[4\\] := 14" NO_FAIL_REGEX REQUIRES hostfs bv)
# A file with no row for the step that first reads it ends the run there.
add_raw_repl_test(cli-file_without_a_row_for_its_first_read_ends_the_run
	"printf '5\\n6\\n' > cli_none.txt; printf 'i1:bv[8] := in file(\"cli_none.txt\").\\nrun 4 steps always ([t < 2] ? o1[t]:bv[8] = 0 : o1[t]:bv[8] = i1[t])\\nquit\\n' | ${TAU_RUN}; rm -f cli_none.txt; echo end"
	"o1\\[1\\] := 0[^~]*Execution step: 2[^~]*end" FAIL_REGEX "o1\\[2\\] :=" REQUIRES hostfs bv)

# A stream read for its first steps only is not read after them, so a file
# with a row for each of those steps does not end the run.
add_raw_repl_test(cli-short_file_read_for_the_first_steps_only
	"printf '1\\n2\\n3\\n' > cli_short.txt; printf 'i1:bv[8] := in file(\"cli_short.txt\").\\no1:bv[8] := out console.\\nrun 8 steps G (([t < 3] -> o1[t]:bv[8] = i1[t]:bv[8]) && ([t >= 3] -> o1[t]:bv[8] = { 7 }:bv[8]))\\nquit\\n' | ${TAU_RUN}; rm -f cli_short.txt"
	"o1\\[0\\] := \\{ 1 \\}[^~]*o1\\[1\\] := 2[^~]*o1\\[2\\] := 3[^~]*o1\\[3\\] := 7[^~]*o1\\[7\\] := 7" NO_FAIL_REGEX REQUIRES hostfs)
# Reading stops and starts again: the rows stay aligned with the steps, so the
# steps that read again take their own rows.
add_raw_repl_test(cli-file_read_stops_and_starts_again
	"printf '1\\n2\\n3\\n4\\n5\\n6\\n' > cli_resume.txt; printf 'i1:bv[8] := in file(\"cli_resume.txt\").\\no1:bv[8] := out console.\\nrun 6 steps G (([t < 2] -> o1[t]:bv[8] = i1[t]:bv[8]) && ([t >= 2] && [t < 4] -> o1[t]:bv[8] = { 7 }:bv[8]) && ([t >= 4] -> o1[t]:bv[8] = i1[t]:bv[8]))\\nquit\\n' | ${TAU_RUN}; rm -f cli_resume.txt"
	"o1\\[0\\] := \\{ 1 \\}[^~]*o1\\[1\\] := 2[^~]*o1\\[2\\] := 7[^~]*o1\\[3\\] := 7[^~]*o1\\[4\\] := 5[^~]*o1\\[5\\] := 6" NO_FAIL_REGEX REQUIRES hostfs)
# A file that ends while its stream is still read ends the run there.
add_raw_repl_test(cli-short_file_still_read_ends_the_run
	"printf '1\\n2\\n' > cli_end.txt; printf 'i1:bv[8] := in file(\"cli_end.txt\").\\no1:bv[8] := out console.\\nrun 5 steps G (o1[t]:bv[8] = i1[t]:bv[8])\\nquit\\n' | ${TAU_RUN}; rm -f cli_end.txt; echo end"
	"o1\\[0\\] := \\{ 1 \\}[^~]*o1\\[1\\] := 2[^~]*end" FAIL_REGEX "o1\\[2\\] :=" REQUIRES hostfs)

# --- limit options (2026-08-17 unified limit options) ------------------------
# One end-to-end round trip per wiring style: the CLI flag must land in the
# library global the REPL's `get` reads back. One cap, one gc knob (decimal
# value), and one of the pre-existing interpreter options now readable from
# the REPL cover the three distinct code paths in main.cpp's apply block.
add_repl_test(cli-time_limit_flag
	"get time-limit" "time-limit: *9" NO_TRACE
	FLAGS --time-limit 9)

# Without the flag the library's own default (or its TAU_* variable) applies.
add_repl_test(cli-time_limit_default
	"get time-limit" "time-limit: *0" NO_FAIL_REGEX NO_TRACE)
# A TAU_ variable one edit away from the variable of an option is read by
# nothing: tau names the variable it may stand for, and the option keeps its
# value.
add_repl_test(cli-misspelled_option_variable_warns "get time-limit"
	"name=TAU_TIME_LIMI expected=TAU_TIME_LIMIT"
	FAIL_REGEX "time-limit: *3[^0-9]|Error"
	ENV TAU_TIME_LIMI=3 NO_TRACE)
# A TAU_ variable far from the variable of every option gives no warning.
add_repl_test(cli-other_tau_variable_is_quiet "get time-limit"
	"time-limit: *[0-9]+" FAIL_REGEX "No option reads|Error"
	ENV TAU_BUILD_JOBS=4 NO_TRACE)
add_repl_test(cli-gc_growth_factor_flag
	"get gc-growth-factor" "gc-growth-factor: *2.5" NO_TRACE
	FLAGS --gc-growth-factor 2.5)

# -K is --ba-component-factoring alone: the help shows it once.
add_raw_repl_test(cli-help_short_k_is_ba_component_factoring
	"${TAU_RUN} --help" "--ba-component-factoring\t-K\t")
add_raw_repl_test(cli-help_short_k_once
	"echo \"count=$(${TAU_RUN} --help | grep -c \"\t-K\t\")\""
	"count=1\n" NO_FAIL_REGEX)
# -T was the short form of the ltl-timeout, which is gone: no option has it,
# and the command line refuses it.
add_raw_repl_test(cli-help_no_short_t
	"${TAU_RUN} --help" "--time-limit" FAIL_REGEX "\t-T\t")
add_raw_repl_test(cli-short_t_is_unknown
	"out=$(${TAU_RUN} -T 1 -e 'get time-limit' 2>&1); echo \"exit=$? $out\""
	"exit=[1-9][0-9]* .*Unknown option" NO_FAIL_REGEX)

# --help lists the new options.
add_raw_repl_test(cli-help_lists_limit_options
	"${TAU_RUN} --help"
	"time-limit" NO_FAIL_REGEX)

# The temporal searches have no step cap of their own: the time and memory
# limits bound them.
# The command line refuses the removed options, long and short, and --help
# lists neither.
foreach(_test_option IN ITEMS
	"cli-help_has_no_temporal_step_caps|--help"
	"cli-max_fixpoint_steps_flag_is_unknown|--max-fixpoint-steps"
	"cli-max_flag_search_steps_flag_is_unknown|--max-flag-search-steps"
	"cli-short_fixpoint_flag_is_unknown|-f"
	"cli-short_flag_search_flag_is_unknown|-F")
	string(REPLACE "|" ";" _pair "${_test_option}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _option)
	add_test(NAME "test_repl-${_name}" COMMAND "${CMAKE_COMMAND}"
		"-DTAU=${TAU_LAUNCHER}" "-DOPTION=${_option}"
		-P "${CMAKE_CURRENT_LIST_DIR}/../check_temporal_cap_cli.cmake")
	tau_repl_measure_case("test_repl-${_name}")
endforeach()

# --- every limit flag, long AND short form (2026-08-17 coverage plan) --------
# Each row: testname|longflag|shortflag|value|get-option|expected-value.
# The round trip proves flag -> given_count() -> api setter -> library global
# -> get.
# Values are distinct from the defaults so a silently-ignored flag fails.
# An empty shortflag field means the option has no short form.
set(TAU_CLI_LIMIT_ROWS
	"spec_size_warn|spec-size-warn|w|4096|spec-size-warn|4096"
	"block_max_splits|block-max-splits|p|512|block-max-splits|512"
	"block_max_rounds|block-max-rounds|r|33|block-max-rounds|33"
	"ba_decision_pins|ba-decision-pins|N|77|ba-decision-pins|77"
	"block_squeeze_cap|block-squeeze-cap|z|64|block-squeeze-cap|64"
	"max_def_passes|max-def-passes|P|40|max-def-passes|40"
	"max_enum_steps|max-enum-steps|E|33|max-enum-steps|33"
	"max_probe_steps|max-probe-steps|M|44|max-probe-steps|44"
	"max_rewrite_rounds|max-rewrite-rounds|R|21|max-rewrite-rounds|21"
	"gc_min_size|gc-min-size|G|512|gc-min-size|512"
	"gc_growth_factor|gc-growth-factor|W|2.5|gc-growth-factor|2.5"
	"max_consistency_subsets|max-consistency-subsets|j|9|max-consistency-subsets|9"
	"cache_bound|cache-bound|A|123|cache-bound|123"
	"max_cover_products|max-cover-products|n|9|max-cover-products|9"
	"time_limit|time-limit||30|time-limit|30"
	"memory_limit|memory-limit||4096|memory-limit|4096"
	"ltl_max_observations|ltl-max-observations||5|ltl-max-observations|5"
	"ltl_self_check_steps|ltl-self-check-steps||5|ltl-self-check-steps|5"
	"ltl_fixed_step_split_max_bits|ltl-fixed-step-split-max-bits||5|ltl-fixed-step-split-max-bits|5"
	"ltl_max_game_aps|ltl-max-game-aps||5|ltl-max-game-aps|5"
	"ltl_mealy_max_states|ltl-mealy-max-states||77|ltl-mealy-max-states|77"
	"ltl_mealy_max_edges|ltl-mealy-max-edges||99|ltl-mealy-max-edges|99"
	"program_set_max_disjuncts|program-set-max-disjuncts||9|program-set-max-disjuncts|9"
	"compile_max_table_edges|compile-max-table-edges||50|compile-max-table-edges|50"
	"compile_build_timeout|compile-build-timeout||50|compile-build-timeout|50"
	"normalize_timeout|normalize-timeout||50|normalize-timeout|50"
	"bf_dependence_max_nodes|bf-dependence-max-nodes||1000|bf-dependence-max-nodes|1000"
	"log_max_nodes|log-max-nodes||1000|log-max-nodes|1000"
)
foreach(row IN LISTS TAU_CLI_LIMIT_ROWS)
	string(REPLACE "|" ";" f "${row}")
	list(GET f 0 nm)
	list(GET f 1 lflag)
	list(GET f 2 sflag)
	list(GET f 3 val)
	list(GET f 4 opt)
	list(GET f 5 expect)
	add_repl_test(cli-limit_long-${nm}
		"get ${opt}" "${opt}: *${expect}" NO_TRACE
		FLAGS --${lflag} ${val})
	if(NOT sflag STREQUAL "")
		add_repl_test(cli-limit_short-${nm}
			"get ${opt}" "${opt}: *${expect}" NO_TRACE
			FLAGS -${sflag} ${val})
	endif()
	add_raw_repl_test(cli-help_lists-${nm}
		"${TAU_RUN} --help"
		"${lflag}" NO_FAIL_REGEX)
endforeach()

# --- bv-blastdepth CLI flag (BA-declared option) -----------------------------
# bv declares bv-blastdepth as its own option, addressed bv-blastdepth, present
# when bv is in the configured pack -- hence gated by hand here rather than
# through the uniform TAU_CLI_LIMIT_ROWS loop.
add_repl_test(cli-bv_blastdepth_flag
	"get bv-blastdepth" "bv-blastdepth: *8" NO_TRACE
	FLAGS --bv-blastdepth 8)

# --- bv-case-split-max-tests CLI flag (BA-declared option) -------------------
# bv declares case-split-max-tests as its own option, addressed
# bv-case-split-max-tests, present when bv is in the configured pack -- hence
# gated by hand here rather than through the uniform TAU_CLI_LIMIT_ROWS loop.
add_repl_test(cli-bv_case_split_max_tests_flag
	"get bv-case-split-max-tests" "bv-case-split-max-tests: *5" NO_TRACE
	FLAGS --bv-case-split-max-tests 5)
add_repl_test(cli-bv_case_split_max_growth_flag
	"get bv-case-split-max-growth" "bv-case-split-max-growth: *5" NO_TRACE
	FLAGS --bv-case-split-max-growth 5)

# --- bv-solve-timeout CLI flag (BA-declared option) --------------------------
add_repl_test(cli-bv_solve_timeout_flag
	"get bv-solve-timeout" "bv-solve-timeout: *7" NO_TRACE
	FLAGS --bv-solve-timeout 7)
# no time limit unless the user sets one
add_repl_test(cli-bv_solve_timeout_default_is_no_limit
	"get bv-solve-timeout" "bv-solve-timeout: *0[\r\n]" NO_TRACE
	FAIL_REGEX "bv-solve-timeout: *[1-9]")
add_repl_test(cli-bv_solve_timeout_set_value_is_kept
	"set bv-solve-timeout 7. get bv-solve-timeout" "bv-solve-timeout: *7[\r\n]" NO_TRACE)

# --- preprocessing default (GitHub #74) --------------------------------------
# The CLI's own option table used to hardcode its own default of `true`, so
# every plain `tau` invocation silently overrode the library's
# `preprocessing` global, and the single-lookback bv accumulator from #74
# hung on the CLI while completing instantly through the API. This test
# checks that the CLI reports the library's value, whatever it is, instead
# of holding a second hardcoded default. Drives the plain CLI, no -B given:
# it must finish and produce the reporter's expected 5, 8, 8. The input
# prompt answers `q` with a parse Error (that is how the run is ended
# without a tty), so no FAIL regex here.
add_repl_test(cli-blasting_default_off
	"get preprocessing" "preprocessing: *false" NO_TRACE)

add_multiline_repl_test(cli-issue74_bv_accumulator_default_flags
	"o0s\\[2\\] := 8"
	NO_FAIL_REGEX STDIN "i1:bv[8] := in console.\\nrun (o0s[0]:bv[8] = {#x05}:bv[8]) && G([t > 0] -> o0s[t]:bv[8] = o0s[t-1]:bv[8] + i1[t]:bv[8]).\\n3\\n0\\nq\\nq\\n"
	TIMEOUT 120)

# --- bv widening flags -------------------------------------------------------
# --bv-widening and --bv-max-width reach the api before the REPL. main.cpp
# applies them unconditionally, unlike -B. Each command text names bv, so the
# helper pack gate covers them.
add_repl_test(cli-bv_widening_flag
	"get bv-widening" "bv-widening: *true" NO_TRACE
	FLAGS --bv-widening)
add_repl_test(cli-bv_widening_flag_value
	"get bv-widening" "bv-widening: *true" NO_TRACE
	FLAGS --bv-widening true)
add_repl_test(cli-bv_max_width_flag
	"get bv-max-width" "bv-max-width: *64" NO_TRACE
	FLAGS --bv-max-width 64)
# The flag changes the answer: 16 * 16 = 0 holds at 8 bits only modularly.
add_repl_test(cli-bv_widening_flag_changes_semantics
	"sat {16}:bv[8] * {16}:bv[8] = {0}:bv[8]" "%1.*: F" NO_TRACE
	FLAGS --bv-widening)
# A width past the widest bitvector type is undecidable: the entry point
# reports the error and answers with no verdict at all. The error IS the
# expected output, so no FAIL regex. The cap/width numbers travel as report
# attrs (limit=.. width=..) instead of being spliced into the sentence
# (bv_widening.tmpl.h).
add_repl_test(cli-bv_widening_past_the_widest_type
	"sat <:o>:bv[40000] = <:x> * <:y>" "required width exceeds the widest bitvector type" NO_FAIL_REGEX NO_TRACE
	FLAGS --bv-widening)
# bv-max-width is retired: 12, which refused the width 16 of this product,
# changes nothing.
add_repl_test(cli-bv_max_width_flag_has_no_effect
	"sat <:o>:bv[8] = <:x> * <:y>" ": T" FAIL_REGEX "exceeds" NO_TRACE
	FLAGS --bv-widening --bv-max-width 12)
# Spec-file mode gets the flags too (they are applied before the file
# runs): a one-step run of the guard-free saturating add stores 200, not 44.
add_multiline_repl_test(cli-bv_widening_spec_file_mode
	"o1\\[0\\] := 200"
	NO_FAIL_REGEX STDIN "i1:bv[8] := in console.\\ni2:bv[8] := in console.\\nrun always o1[t]:bv[8] = min(i1[t] + i2[t], {200}:bv[8]).\\n200\\n100\\nq\\nq\\n"
	FLAGS --bv-widening TIMEOUT 120)

# With multi-character names `xy` is one variable, so a printed conjunction
# must keep its `&` to read back as the same formula.
add_repl_test(cli-no_charvar_prints_conjunction
	"normalize (ab:sbf & c_:sbf) = 0:sbf." "(ab:sbf&c_|c_:sbf&ab) = 0"
	FLAGS --charvar=false --color=false -S error NO_TRACE
	FAIL_REGEX "Error|abc_|c_ab")

# A byte no rule takes is reported where it is, written \xNN, never
# dropped: ASCII 22 (Ctrl-V) was deleted even inside a word, so `s<22>at T`
# ran `sat T`.
add_multiline_repl_test(cli-ctrl_v_is_reported
	"Unexpected '\\\\x16' at 1:12 \\(12\\): sat x = 0 &\\\\x16"
	FAIL_REGEX "%1[^:]*: F" STDIN "sat x = 0 &\\026& x != 0\\nq\\n"
	TIMEOUT 60)
add_multiline_repl_test(cli-ctrl_v_inside_a_word_is_reported
	"Unexpected '\\\\x16' at 1:2 \\(2\\): s\\\\x16"
	FAIL_REGEX "%1[^:]*: T" STDIN "s\\026at T\\nq\\n" TIMEOUT 60)
# A browser REPL page drops the byte these cases type, so the browser suite
# cannot replay them.
foreach(_tau_case ctrl_v_is_reported ctrl_v_inside_a_word_is_reported)
	if(TEST "test_repl-cli-${_tau_case}")
		set_property(TEST "test_repl-cli-${_tau_case}" APPEND PROPERTY
			LABELS browser_skip)
	endif()
endforeach()
# A character outside ASCII is quoted whole in a parse error and its excerpt
# (the parser quotes the first byte of `é` alone, invalid UTF-8), and a byte
# that starts no character is written as \xNN. The cases need their exact
# bytes, which PowerShell does not pipe, so they run where bash pipes them.
if(NOT CMAKE_HOST_WIN32)
	add_multiline_repl_test(cli-parse_error_quotes_whole_characters
		"Unexpected 'é' at 1:1 \\(1\\): é"
		NO_FAIL_REGEX STDIN "\\303\\251\\nq\\n" TIMEOUT 60)
	add_multiline_repl_test(cli-parse_error_writes_a_broken_byte
		"Unexpected '\\\\xc3' at 1:1 \\(1\\): \\\\xc3"
		NO_FAIL_REGEX STDIN "\\303x\\nq\\n" TIMEOUT 60)
	# a browser REPL page drops the byte, as it drops a Ctrl-V
	if(TEST "test_repl-cli-parse_error_writes_a_broken_byte")
		set_property(TEST "test_repl-cli-parse_error_writes_a_broken_byte"
			APPEND PROPERTY LABELS browser_skip)
	endif()
	add_multiline_repl_test(cli-parse_error_quotes_a_three_byte_character
		"Unexpected '—' at 1:7 \\(7\\): sat T —"
		NO_FAIL_REGEX STDIN "sat T \\342\\200\\224\\nq\\n" TIMEOUT 60)
endif()
# ltl-guard-max-cubes is gone (a HOA label is read into all its cubes): its
# flag and the short form -U are unknown, and tau ends with exit status 1
# before any command runs.
add_raw_repl_test(cli-ltl_guard_max_cubes_flag_is_unknown
	"out=$(${TAU_RUN} --ltl-guard-max-cubes 3 -e 'sat T' 2>&1); echo \"exit=$? $out\""
	"exit=1 [^\r\n]*Unknown option \\(name=--ltl-guard-max-cubes\\)"
	FAIL_REGEX "exit=[02-9]|%[0-9]+: ")
add_raw_repl_test(cli-ltl_guard_max_cubes_short_flag_is_unknown
	"out=$(${TAU_RUN} -U 3 -e 'sat T' 2>&1); echo \"exit=$? $out\""
	"exit=1 [^\r\n]*Unknown option \\(name=-U\\)"
	FAIL_REGEX "exit=[02-9]|%[0-9]+: ")
# a spec file that does not parse is reported and the run ends
add_raw_repl_test(cli-spec_file_parse_error
	"printf 'o1[t] = = 1.\\n' > cli_bad_spec_fixture.tau && ${TAU_RUN} cli_bad_spec_fixture.tau -q < /dev/null; r=$?; rm -f cli_bad_spec_fixture.tau; exit $r"
	"Syntax Error: Unexpected '='" NO_FAIL_REGEX REQUIRES hostfs)
# ... at the line of the file where it is, not that of the statement
add_raw_repl_test(cli-spec_file_parse_error_names_its_line
	"printf 'o1 : tau := out console.\\n\\nG (o1[t] = ).\\n' > cli_bad_line_fixture.tau && ${TAU_RUN} cli_bad_line_fixture.tau -q < /dev/null; r=$?; rm -f cli_bad_line_fixture.tau; exit $r"
	"Syntax Error: Unexpected '\\)' at 3:12 " NO_FAIL_REGEX REQUIRES hostfs)

# --color false and set color off reach the reports, which print through the
# global colors and not the prompt's
add_raw_repl_test(cli-color_false_reaches_reports
	"${TAU_RUN} --color false --benchmarks false -e 'get nosuch' 2>&1 | grep -c \"$(printf '\\033')\"; echo end"
	"^0\nend" NO_FAIL_REGEX)
add_raw_repl_test(cli-set_color_off_reaches_reports
	"printf 'set color off\\nget nosuch\\nquit\\n' | ${TAU_RUN} -X --benchmarks false 2>&1 | grep 'Unknown option' | grep -c \"$(printf '\\033')\"; echo end"
	"^0\nend" NO_FAIL_REGEX)

# Each print uses the color and highlighting switches in force: set after a
# first print, they color the next one, and color off after a colored print
# leaves none.
add_raw_repl_test(cli-highlighting_set_after_a_first_print_colors_the_next
	"${TAU_RUN} --benchmarks false -e 'n x = 0. set color on. set highlighting on. n y = 0' 2>&1 | grep '%2' | grep -o \"$(printf '\\033')\\[[0-9;]*m\" | grep -vc '\\[0m'; echo end"
	"^[1-9][0-9]*\nend" NO_FAIL_REGEX)
add_raw_repl_test(cli-color_off_after_a_colored_print_leaves_none
	"${TAU_RUN} --benchmarks false -e 'set color on. set highlighting on. n x = 0. set color off. n y = 0' 2>&1 | grep '%2' | grep -c \"$(printf '\\033')\"; echo end"
	"^0\nend" NO_FAIL_REGEX)

# Colors are on by default in a REPL writing to a terminal only; --color and
# TAU_COLOR decide everywhere.
add_repl_test(cli-color_default_off_in_evaluate "get color" "color: *false")
add_raw_repl_test(cli-color_default_plain_in_evaluate
	"${TAU_RUN} --benchmarks false -e 'get nosuch' 2>&1 | grep -c \"$(printf '\\033')\"; echo end"
	"^0\nend" NO_FAIL_REGEX)
add_raw_repl_test(cli-color_true_in_evaluate
	"${TAU_RUN} --color true --benchmarks false -e 'get nosuch' 2>&1 | grep -c \"$(printf '\\033')\"; echo end"
	"^[1-9][0-9]*\nend" NO_FAIL_REGEX)
add_raw_repl_test(cli-color_default_plain_in_piped_repl
	"printf 'get color\\nget nosuch\\nquit\\n' | ${TAU_RUN} -X --benchmarks false 2>&1 | grep 'Unknown option' | grep -c \"$(printf '\\033')\"; echo end"
	"^0\nend" NO_FAIL_REGEX)
add_raw_repl_test(cli-color_true_env_in_piped_repl
	"printf 'get nosuch\\nquit\\n' | TAU_COLOR=true ${TAU_RUN} -X --benchmarks false 2>&1 | grep 'Unknown option' | grep -c \"$(printf '\\033')\"; echo end"
	"^[1-9][0-9]*\nend" NO_FAIL_REGEX)
add_raw_repl_test(cli-color_true_env_in_evaluate
	"TAU_COLOR=true ${TAU_RUN} --benchmarks false -e 'get nosuch' 2>&1 | grep -c \"$(printf '\\033')\"; echo end"
	"^[1-9][0-9]*\nend" NO_FAIL_REGEX)
add_raw_repl_test(cli-color_false_flag_in_repl
	"printf 'get nosuch\\nquit\\n' | ${TAU_RUN} -X --color false --benchmarks false 2>&1 | grep 'Unknown option' | grep -c \"$(printf '\\033')\"; echo end"
	"^0\nend" NO_FAIL_REGEX)
add_raw_repl_test(cli-color_false_env_in_repl
	"printf 'get nosuch\\nquit\\n' | TAU_COLOR=false ${TAU_RUN} -X --benchmarks false 2>&1 | grep 'Unknown option' | grep -c \"$(printf '\\033')\"; echo end"
	"^0\nend" NO_FAIL_REGEX)

# a second spec file is an error, not silently dropped
add_raw_repl_test(cli-extra_spec_file_refused
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[8] = 1).\\n' > \"$d/a.tau\" && cp \"$d/a.tau\" \"$d/b.tau\" && ${TAU_RUN} \"$d/a.tau\" \"$d/b.tau\"; r=$?; rm -rf \"$d\"; echo exit=$r"
	"exactly one spec file is expected.*exit=1" NO_FAIL_REGEX REQUIRES hostfs)

# --- -S / --severity -----------------------------------------------------------
# warning is a word of -S as of `set severity`, and the REPL reads it back
add_repl_test(cli-severity_warning_flag "get severity" "severity: *warning"
	FLAGS -S warning NO_TRACE)

# --- -e / --evaluate -----------------------------------------------------------
# -e is the whole input: a command that ends too early is a syntax error like
# any other, printed with or without --error-quits, not a silent exit 2.
add_raw_repl_test(cli-evaluate_incomplete_command_is_a_syntax_error
	"out=$(${TAU_RUN} -e 'sat ((' 2>&1); echo \"exit=$? $out\""
	"exit=0 .*Syntax Error: Unexpected end of file at 1:7" NO_FAIL_REGEX)
add_raw_repl_test(cli-evaluate_incomplete_command_error_quits
	"out=$(${TAU_RUN} --error-quits -e 'sat ((' 2>&1); echo \"exit=$? $out\""
	"exit=1 .*Syntax Error: Unexpected end of file at 1:7" NO_FAIL_REGEX)
# -e is given once; several commands go in one -e, separated by '.'.
add_raw_repl_test(cli-evaluate_given_twice_is_refused
	"out=$(${TAU_RUN} -c false -e 'sat T' -e 'sat F' 2>&1); echo \"exit=$? $out\""
	"exit=1 .*-e/--evaluate may be given only once" NO_FAIL_REGEX)
add_raw_repl_test(cli-evaluate_long_form_given_twice_is_refused
	"out=$(${TAU_RUN} -c false --evaluate='sat T' -e 'sat F' 2>&1); echo \"exit=$? $out\""
	"exit=1 .*-e/--evaluate may be given only once" NO_FAIL_REGEX)
add_raw_repl_test(cli-evaluate_long_form_with_separate_value_given_twice_is_refused
	"out=$(${TAU_RUN} -c false --evaluate 'sat T' -e 'sat F' 2>&1); echo \"exit=$? $out\""
	"exit=1 .*-e/--evaluate may be given only once" NO_FAIL_REGEX)
# a short bundle ending in e takes the next word as its value
add_raw_repl_test(cli-evaluate_in_a_bundle_given_twice_is_refused
	"out=$(${TAU_RUN} -c false -He 'sat T' -e 'sat F' 2>&1); echo \"exit=$? $out\""
	"exit=1 .*-e/--evaluate may be given only once" NO_FAIL_REGEX)
# the options end at --, so the -e after it is no option and not counted:
# it stands where the name of a specification file does
add_raw_repl_test(cli-evaluate_after_double_dash_is_not_counted
	"out=$(${TAU_RUN} -c false -e 'sat T' -- -e 'sat F' 2>&1); echo \"exit=$? $out\""
	"exit=1 .*-e/--evaluate takes the whole input and cannot be combined"
	FAIL_REGEX "may be given only once")
# The -e options are counted only of a command line the options parser
# accepted: a mistyped option is reported as what it is. `-license` reads
# as a bundle ending in e, and was refused as a second -e.
add_raw_repl_test(cli-evaluate_after_a_mistyped_option_reports_the_option
	"out=$(${TAU_RUN} -c false -license on -e 'sat T' 2>&1); echo \"exit=$? $out\""
	"exit=1 .*Unknown option \\(name=-license\\)" FAIL_REGEX "may be given only once")
add_raw_repl_test(cli-evaluate_several_commands_in_one
	"${TAU_RUN} -c false -e 'sat T. sat F'"
	"%1: T.*%2: F")
# -e reads no console value: a run that waits for one ends right after its
# command, before the next command of the same -e. Under --error-quits the
# second run does not write, and a `stop` after it does not hide the
# missing value.
add_raw_repl_test(cli-evaluate_waiting_run_ends_before_the_next_command
	"${TAU_RUN} --error-quits -e 'run 1 step G(o[t]:sbf = i[t]:sbf). run 1 step G(o2[t]:sbf = 1).' < /dev/null 2>&1; echo rc=$?"
	"the run waits for the value of a console input[^~]*value=i\\[0\\][^~]*rc=1\n"
	FAIL_REGEX "o2\\[0\\] := |rc=0")
add_raw_repl_test(cli-evaluate_waiting_run_not_hidden_by_stop
	"${TAU_RUN} --error-quits -e 'run 1 step G(o[t]:sbf = i[t]:sbf). stop.' < /dev/null 2>&1; echo rc=$?"
	"the run waits for the value of a console input[^~]*value=i\\[0\\][^~]*rc=1\n"
	FAIL_REGEX "rc=0")
# Values on standard output, diagnostics and timings on standard error, in
# the REPL as in the file runner: a rejected console value and the timings
# of a step leave standard output to the values.
add_raw_repl_test(cli-run_retry_diagnostic_on_stderr
	"printf 'run 1 step G(o[t]:bv[1] = i[t])\\n2\\n1\\n' | ${TAU_RUN} -X -b false 2>/dev/null"
	"o\\[0\\] := 1" FAIL_REGEX "failed to parse|Failed to read step input")
add_raw_repl_test(cli-run_retry_diagnostic_is_printed
	"printf 'run 1 step G(o[t]:bv[1] = i[t])\\n2\\n1\\n' | ${TAU_RUN} -X -b false 2>&1 >/dev/null"
	"failed to parse the input value for the stream" NO_FAIL_REGEX)
# and without the timings of the step it retries, under -b false
add_raw_repl_test(cli-run_retry_diagnostic_has_no_timings
	"printf 'run 1 step G(o[t]:bv[8] = i[t]:bv[8])\\n#b102\\n#x03\\n' | ${TAU_RUN} -X -b false 2>&1"
	"failed to parse the input value for the stream[^~]*o\\[0\\] := 3"
	FAIL_REGEX "read_step_inputs|µs" REQUIRES bv)
add_raw_repl_test(cli-run_step_timings_on_stderr
	"${TAU_RUN} -c false -b true -e 'run 1 step G(o[t]:sbf = 0)' 2>/dev/null"
	"Execution step: 0[^~]*o\\[0\\] := 0" FAIL_REGEX "read_step_inputs")
add_raw_repl_test(cli-run_step_timings_are_printed
	"${TAU_RUN} -c false -b true -e 'run 1 step G(o[t]:sbf = 0)' 2>&1 >/dev/null"
	"read_step_inputs" NO_FAIL_REGEX)
# -e is the whole input: next to a spec file or a verb it is refused, not
# dropped while the file runs or the verb works.
add_raw_repl_test(cli-evaluate_with_a_spec_file_is_refused
	"d=$(mktemp -d) && printf 'G (o1[t] = 0).\\n' > $d/s.tau && out=$(${TAU_RUN} -e 'sat F' $d/s.tau 2>&1 </dev/null); echo \"exit=$? $out\"; rm -rf $d"
	"exit=1 .*-e/--evaluate takes the whole input and cannot be combined" NO_FAIL_REGEX)
add_raw_repl_test(cli-evaluate_with_a_verb_is_refused
	"d=$(mktemp -d) && printf 'G (o1[t] = 0).\\n' > $d/s.tau && out=$(${TAU_RUN} -e 'sat T' gen $d/s.tau -o $d/out 2>&1 </dev/null); echo \"exit=$? $out\"; test ! -e $d/out || echo generated; rm -rf $d"
	"exit=1 .*-e/--evaluate takes the whole input and cannot be combined" FAIL_REGEX "generated")
# an empty -e is an empty input: it evaluates nothing and does not start the
# REPL (the stdin would be read as its lines)
add_raw_repl_test(cli-evaluate_empty_is_no_repl
	"out=$(echo 'sat F' | ${TAU_RUN} -e '' 2>&1); echo \"exit=$? out=[$out]\""
	"exit=0 out=\\[\\]" NO_FAIL_REGEX)
# The console keeps the indentation it was asked for.
add_repl_test(cli-indenting_shows_on_the_console
	"run 1 step G (o1[t] = { always (o2[t] = 0 && o3[t] = 0) }:tau)"
	"o1\\[0\\] := always [(][\r\n]" FLAGS --indenting true)

# A retired option is named after the list, without a description of what it
# no longer does; it is still accepted.
add_raw_repl_test(cli-help_retired_options_apart
	"${TAU_RUN} --help"
	"--version\t-v[^\n]*\n\nRetired options, accepted for older command lines[^\n]*:\n[^:]*--max-def-passes[^:]*\nCommands:"
	FAIL_REGEX "[(]no effect[)]|\tno effect")

# A value typed or piped in where the run asks for none is the value of the next
# read. The rule of these files reads i1 from step 1 or 3 on; the first steps are
# not asked about, and no line is lost.
function(cli_typed_values name spec lines regex)
	cmake_parse_arguments(PARSE_ARGV 4 _c "" "FLAGS;NOT" "")
	if(_c_NOT)
		string(PREPEND _c_NOT "|")
	endif()
	set(_f "cli_typed_${name}.tau")
	add_raw_repl_test(cli-typed_values_${name}
		"printf 'i1 : bv[8] := in console.\\no1 : bv[8] := out console.\\n${spec}.\\n' > ${_f}; printf '${lines}' | ${TAU_RUN} ${_c_FLAGS} ${_f} 2>&1"
		"${regex}" FAIL_REGEX "Error|Assertion|Aborted${_c_NOT}" REQUIRES bv hostfs)
endfunction()
set(_cli_back "(always ([t >= 1] -> o1[t] = i1[t])) && o1[0] = 0")
set(_cli_late "always ([t < 3] ? o1[t] = 0 : o1[t] = i1[t])")
set(_cli_later "(always ([t >= 1] -> (o2[t-1]:bv[1] = 1 ? o1[t] = i1[t] : o1[t] = 0))) && o1[0] = 0 && o2[0] = 0 && (always ([t >= 1] -> o2[t] != o2[t-1]))")
cli_typed_values(from_step_1 "${_cli_back}" "5\\n6\\n7\\n"
	"o1\\[1\\] *:= 5\n.*o1\\[2\\] *:= 6\n.*o1\\[3\\] *:= 7\n")
cli_typed_values(from_step_3 "${_cli_late}" "5\\n6\\n7\\n"
	"o1\\[3\\] *:= 5\n.*o1\\[4\\] *:= 6\n.*o1\\[5\\] *:= 7\n")
cli_typed_values(from_step_3_with_q "${_cli_late}" "5\\n6\\n"
	"o1\\[3\\] *:= 5\n.*o1\\[4\\] *:= 6\n" FLAGS -q)
# A toggle opens the read at every other step. The run asks at the steps between, and
# takes what comes there for the next read; the last value is read although the
# input ended.
cli_typed_values(at_steps_without_input "${_cli_later}" "5\\n6\\n7\\n"
	"o1\\[2\\] *:= 5\n.*o1\\[4\\] *:= 6\n.*o1\\[6\\] *:= 7\n")
cli_typed_values(after_an_empty_line "${_cli_later}" "5\\n\\n6\\n"
	"o1\\[2\\] *:= 5\n.*o1\\[4\\] *:= 6\n")

# Nothing reads i1 from step 2 on: the run ends and names what was not read.
cli_typed_values(that_no_step_reads "always ([t < 2] ? o1[t] = i1[t] : o1[t] = 0)"
	"5\\n6\\n7\\n"
	"o1\\[1\\] *:= 6\n.*no step has read what was typed[^\n]*7")

# The first steps of a far time constraint are asked about: q ends the run after one.
cli_typed_values(beside_a_far_constraint "always ([t < 1000] ? o1[t] = 0 : o1[t] = i1[t])"
	"q\\n" "o1\\[0\\] *:= 0\n" NOT "o1\\[1\\]")

# With the standard input closed a run whose input is a file plays all its rows, also
# where the first steps read none, in each writing of the start. FRONT is the rows of
# the steps before the first read.
function(cli_file_with_closed_input name front spec regex)
	set(_f "cli_file_${name}")
	add_raw_repl_test(cli-file_with_closed_input_${name}
		"printf '${front}5\\n6\\n7\\n' > ${_f}.in; printf 'i1 : bv[8] := in file(\"${_f}.in\").\\no1 : bv[8] := out console.\\n${spec}.\\n' > ${_f}.tau; ${TAU_RUN} ${_f}.tau < /dev/null"
		"${regex}.*the run cannot go on: the file \"${_f}.in\" of `i1` has no row for step [46] "
		FAIL_REGEX "Error|Assertion|Aborted" REQUIRES bv hostfs)
endfunction()
cli_file_with_closed_input(from_step_1 "0\\n" "${_cli_back}"
	"o1\\[1\\] *:= 5\n.*o1\\[2\\] *:= 6\n.*o1\\[3\\] *:= 7\n")
cli_file_with_closed_input(one_step_later "0\\n" "(always o1[t+1] = i1[t+1]) && o1[0] = 0"
	"o1\\[1\\] *:= 5\n.*o1\\[2\\] *:= 6\n.*o1\\[3\\] *:= 7\n")
# The row of a tuple is one of its file as well.
add_raw_repl_test(cli-file_with_closed_input_of_a_tuple
	"printf '{ a: \"1\", b: \"0\" }\\n{ a: \"0\", b: \"1\" }\\n' > cli_file_tuple.in; printf 'type Point = {a: sbf, b: sbf}.\\ni : Point := in file(\"cli_file_tuple.in\").\\no : Point := out console.\\nalways o[t] = i[t].\\n' > cli_file_tuple.tau; ${TAU_RUN} cli_file_tuple.tau < /dev/null"
	"o\\[1\\] := { a: \"0\", b: \"1\" }.*the run cannot go on: the file \"cli_file_tuple.in\" of `i` has no row for step 2 "
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES sbf hostfs)
cli_file_with_closed_input(from_step_3 "0\\n0\\n0\\n" "${_cli_late}"
	"o1\\[3\\] *:= 5\n.*o1\\[4\\] *:= 6\n.*o1\\[5\\] *:= 7\n")
