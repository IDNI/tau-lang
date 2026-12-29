#
# `tau import-tlsf` over the TLSF files of tests/syntcomp: each realizable
# file gives a verified circuit through `tau gen --aiger`, which also checks
# the verdict of `realizable`; each unrealizable file gives none.
#

function(add_tlsf_aiger_test name expected)
	add_raw_repl_test(tlsf_import-${name}
		"d=$(mktemp -d) && ${TAU_RUN} import-tlsf ${CMAKE_SOURCE_DIR}/tests/syntcomp/${name}.tlsf -o \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\" && head -1 \"$d/s.aag\"; r=$?; rm -rf \"$d\"; exit $r"
		"${expected}" ${ARGN} REQUIRES hostfs bv ltlsynt)
endfunction()

foreach(_tlsf arbiter2 arbiter2_assumed delay initially_implication toggle
		response_assumed until_handshake)
	add_tlsf_aiger_test(${_tlsf} "\naag [0-9]+ [0-9]+ [0-9]+ [0-9]+ [0-9]+\n")
endforeach()

foreach(_tlsf arbiter2_no_wait predict response_unfair)
	add_tlsf_aiger_test(${_tlsf} "unrealizable: there is no circuit"
		NO_FAIL_REGEX)
endforeach()

# a TLSF signal becomes a bv[1] console stream of its name
add_raw_repl_test(tlsf_import-streams_and_sections
	"${TAU_RUN} import-tlsf ${CMAKE_SOURCE_DIR}/tests/syntcomp/arbiter2_assumed.tlsf"
	"r0 : bv\\[1\\] := in console\\.\n.*g0 : bv\\[1\\] := out console\\.\n.*always" REQUIRES hostfs)

# Both spellings add clauses in file order. PRESET precedes them all.
add_raw_repl_test(tlsf_import-repeated_sections
	"d=$(mktemp -d) && printf 'INFO { TAGS: ignored TARGET: Mealy }\\nMAIN { GUARANTEE { true; } PRESET { false; } GUARANTEES { false; } }\\n' > \"$d/s.tlsf\" && ${TAU_RUN} import-tlsf \"$d/s.tlsf\"; r=$?; rm -rf \"$d\"; exit $r"
	"F && T && F\n" REQUIRES hostfs)

add_raw_repl_test(tlsf_import-moore_target_refused
	"${TAU_RUN} import-tlsf ${CMAKE_SOURCE_DIR}/tests/syntcomp/moore_target_refused.tlsf"
	"tau imports TLSF with a Mealy target only" NO_FAIL_REGEX REQUIRES hostfs)
add_raw_repl_test(tlsf_import-moore_refused
	"${TAU_RUN} import-tlsf ${CMAKE_SOURCE_DIR}/tests/syntcomp/moore_refused.tlsf"
	"Mealy semantics only" NO_FAIL_REGEX REQUIRES hostfs)

add_raw_repl_test(tlsf_import-not_tlsf_refused
	"d=$(mktemp -d) && printf 'MAIN { }\\n' > \"$d/x.tlsf\" && ${TAU_RUN} import-tlsf \"$d/x.tlsf\"; r=$?; rm -rf \"$d\"; exit $r"
	"not a TLSF basic specification" NO_FAIL_REGEX REQUIRES hostfs)

# REQUIRE is read under always and INITIALLY guards the rest; R and W keep
# their operators. INITIALLY reads step 0 only, under an always of its own,
# so the result reads back: gen --aiger decides it
add_raw_repl_test(tlsf_import-require_initially_release_weak_until
	"d=$(mktemp -d) && printf 'INFO { SEMANTICS: Mealy TARGET: Mealy }\\nMAIN { INPUTS { r; } OUTPUTS { g; } INITIALLY { !r; } REQUIRE { r -> X !r; } GUARANTEE { g R r; r W g; } }\\n' > \"$d/s.tlsf\" && ${TAU_RUN} import-tlsf \"$d/s.tlsf\" -o \"$d/s.tau\" && cat \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\"; rm -rf \"$d\""
	"\\(always \\(! \\(r\\[0\\]:bv\\[1\\] = 1\\)\\)\\) -> \\(\\(\\(always \\(\\(r\\[t\\]:bv\\[1\\] = 1\\) -> \\(! \\(r\\[t\\+1\\]:bv\\[1\\] = 1\\)\\)\\)\\) -> [^\n]* R [^\n]* W [^\n]*\n.*the specification is unrealizable: there is no circuit"
	NO_FAIL_REGEX REQUIRES hostfs bv ltlsynt)

add_raw_repl_test(tlsf_import-operator_name_refused
	"d=$(mktemp -d) && printf 'INFO { SEMANTICS: Mealy TARGET: Mealy }\\nMAIN { INPUTS { u; } OUTPUTS { g; } GUARANTEE { G g; } }\\n' > \"$d/s.tlsf\" && ${TAU_RUN} import-tlsf \"$d/s.tlsf\"; r=$?; rm -rf \"$d\"; exit $r"
	"a TLSF signal is named like a Tau operator \\(name=u\\)" NO_FAIL_REGEX REQUIRES hostfs)

# A name is read whole, as in SyFCo: an operator letter inside it is no
# operator, so `grantRead` is not `grant R ead`
add_raw_repl_test(tlsf_import-signal_name_read_whole
	"d=$(mktemp -d) && printf 'INFO { SEMANTICS: Mealy TARGET: Mealy }\\nMAIN { INPUTS { reqWrite; } OUTPUTS { grantRead; } GUARANTEE { G (reqWrite -> grantRead); } }\\n' > \"$d/s.tlsf\" && ${TAU_RUN} import-tlsf \"$d/s.tlsf\"; r=$?; rm -rf \"$d\"; exit $r"
	"\\(always \\(\\(reqWrite\\[t\\]:bv\\[1\\] = 1\\) -> \\(grantRead\\[t\\]:bv\\[1\\] = 1\\)\\)\\)"
	REQUIRES hostfs)
# ... also after `!` and X, and beside an operator: `!isReady` is no
# `(!is) R eady`
function(add_tlsf_formula_test name inputs outputs formula expected)
	add_raw_repl_test(tlsf_import-${name}
		"d=$(mktemp -d) && printf 'INFO { SEMANTICS: Mealy TARGET: Mealy }\\nMAIN { INPUTS { ${inputs} } OUTPUTS { ${outputs} } GUARANTEE { ${formula} } }\\n' > \"$d/s.tlsf\" && ${TAU_RUN} import-tlsf \"$d/s.tlsf\" 2>&1; r=$?; rm -rf \"$d\"; exit $r"
		"${expected}" ${ARGN} REQUIRES hostfs)
endfunction()
add_tlsf_formula_test(name_read_whole_after_not "isReady;" "go;"
	"G (go -> !isReady);"
	"\\(always \\(\\(go\\[t\\]:bv\\[1\\] = 1\\) -> \\(! \\(isReady\\[t\\]:bv\\[1\\] = 1\\)\\)\\)\\)")
add_tlsf_formula_test(name_read_whole_after_next "a;" "hWRITE;"
	"G (a -> X hWRITE);"
	"\\(always \\(\\(a\\[t\\]:bv\\[1\\] = 1\\) -> \\(hWRITE\\[t\\+1\\]:bv\\[1\\] = 1\\)\\)\\)")
add_tlsf_formula_test(name_read_whole_beside_until "isReady;" "aWb;"
	"isReady U !aWb;"
	"\\(isReady\\[t\\]:bv\\[1\\] = 1\\) U \\(! \\(aWb\\[t\\]:bv\\[1\\] = 1\\)\\)")
# A name that ends in such a letter is no glued operator where something else
# is wrong
add_tlsf_formula_test(name_before_other_error "a;" "ackR;" "G (ackR ;"
	"unexpected ';'" NO_FAIL_REGEX)
# TLSF lets U, R and W bind weaker than any other operator, and -> and <->
# alike: `i -> o U i` is `(i -> o) U i` there, which no program satisfies,
# while `i -> (o U i)` has one. Where the two orders differ parentheses are
# asked for, and with them, or where the orders agree, the file is read
set(_order "side by side without parentheses, and TLSF groups them otherwise than usual")
add_tlsf_formula_test(order_imply_until "i;" "o;" "i -> o U i;"
	"line 2: the operators -> and U stand ${_order}" NO_FAIL_REGEX)
add_tlsf_formula_test(order_until_and "i;" "o;" "G (i U o && o);"
	"line 2: the operators && and U stand ${_order}" NO_FAIL_REGEX)
add_tlsf_formula_test(order_imply_equiv "i;" "o;" "G (i -> o <-> i);"
	"line 2: the operators <-> and -> stand ${_order}" NO_FAIL_REGEX)
add_tlsf_formula_test(order_weak_until_until "i;" "o;" "i W o U i;"
	"line 2: the operators W and U stand ${_order}" NO_FAIL_REGEX)
add_tlsf_formula_test(order_release_release "i;" "o;" "i R o R i;"
	"line 2: the operators R and R stand ${_order}" NO_FAIL_REGEX)
add_tlsf_formula_test(order_with_parentheses "i;" "o;" "(i -> o) U i;"
	"\\) -> \\(o\\[t\\]:bv\\[1\\] = 1\\)\\) U \\(i\\[t\\]:bv\\[1\\] = 1\\)")
add_tlsf_formula_test(order_the_same "i;" "o;" "o U i W o; o U i U o; i <-> o -> i;"
	"U \\(\\(i\\[t\\]:bv\\[1\\] = 1\\) W .*U \\(\\(i\\[t\\]:bv\\[1\\] = 1\\) U .*<-> \\(\\(o\\[0\\]:bv\\[1\\] = 1\\) -> ")
# An operator letter that touches a name on one side is refused with its
# line and column: TLSF reads letters and digits side by side as one name,
# so `aU b` and `a Ub` are no until of a and b. No file is written
function(add_tlsf_glued_test name fixture message)
	add_raw_repl_test(tlsf_import-${name}
		"d=$(mktemp -d) && ${TAU_RUN} import-tlsf \"${CMAKE_SOURCE_DIR}/tests/syntcomp/${fixture}\" -o \"$d/s.tau\" 2>&1; r=$?; if [ -e \"$d/s.tau\" ]; then echo written; fi; rm -rf \"$d\"; echo exit=$r"
		"${message}[^\n]*\nexit=1\n$"
		FAIL_REGEX "written|bv\\[1\\]|terminate called|Assertion|Aborted|Segmentation fault"
		REQUIRES hostfs)
endfunction()
add_tlsf_glued_test(operator_touches_name_left names_glued_left.tlsf
	"line 12, column 19: the operator U touches a name, and TLSF reads letters and digits side by side as one name")
add_tlsf_glued_test(operator_touches_name_right names_glued_right.tlsf
	"line 12, column 20: the operator U touches a name, and TLSF reads letters and digits side by side as one name")
# Directly in a block, `aU b;` and `a Ub;` also read as two formulas without
# their ';': the glued operator is still the error named.
add_tlsf_glued_test(operator_touches_name_in_block_left names_glued_block_left.tlsf
	"line 12, column 16: the operator U touches a name, and TLSF reads letters and digits side by side as one name")
add_tlsf_glued_test(operator_touches_name_in_block_right names_glued_block_right.tlsf
	"line 12, column 17: the operator U touches a name, and TLSF reads letters and digits side by side as one name")
# A parenthesis or a comment beside the letter keeps the operator
add_raw_repl_test(tlsf_import-operator_beside_parenthesis_or_comment
	"d=$(mktemp -d) && printf 'INFO { SEMANTICS: Mealy TARGET: Mealy }\\nMAIN { INPUTS { r; } OUTPUTS { g; } GUARANTEE { G ((r)U(g)); r U/* c */g; } }\\n' > \"$d/s.tlsf\" && ${TAU_RUN} import-tlsf \"$d/s.tlsf\"; r=$?; rm -rf \"$d\"; exit $r"
	"\\(always \\(\\(r\\[t\\]:bv\\[1\\] = 1\\) U \\(g\\[t\\]:bv\\[1\\] = 1\\)\\)\\) && \\(\\(r\\[t\\]:bv\\[1\\] = 1\\) U \\(g\\[t\\]:bv\\[1\\] = 1\\)\\)"
	FAIL_REGEX "touches a name" REQUIRES hostfs)
# Tau reads `Go[t]` as `G o[t]`: a signal named so is refused, naming it,
# though a signal o is declared too
add_raw_repl_test(tlsf_import-signal_read_as_operator_refused
	"d=$(mktemp -d) && printf 'INFO { SEMANTICS: Mealy TARGET: Mealy }\\nMAIN { INPUTS { o; Go; } OUTPUTS { g; } GUARANTEE { G (Go -> g); } }\\n' > \"$d/s.tlsf\" && ${TAU_RUN} import-tlsf \"$d/s.tlsf\"; r=$?; rm -rf \"$d\"; exit $r"
	"a TLSF signal starts with a letter that Tau reads as an operator[^\n]*\\(name=Go\\)" NO_FAIL_REGEX REQUIRES hostfs)
# Tau reads `oncereq[t]` as `once req[t]`: a signal starting with the word
# always, sometimes, once or historically is refused, naming it
add_raw_repl_test(tlsf_import-signal_word_prefix_refused
	"d=$(mktemp -d) && printf 'INFO { SEMANTICS: Mealy TARGET: Mealy }\\nMAIN { INPUTS { oncereq; } OUTPUTS { g; } GUARANTEE { G (oncereq -> g); } }\\n' > \"$d/s.tlsf\" && ${TAU_RUN} import-tlsf \"$d/s.tlsf\"; r=$?; rm -rf \"$d\"; exit $r"
	"a TLSF signal starts with a word that Tau reads as an operator[^\n]*\\(name=oncereq\\)" NO_FAIL_REGEX REQUIRES hostfs)
# A signal named like a stream Tau keeps for its own (w_<n>, the internal
# witnesses, here) is refused, naming it, as a stream definition of the
# REPL refuses it
add_raw_repl_test(tlsf_import-reserved_stream_name_refused
	"d=$(mktemp -d) && printf 'INFO { SEMANTICS: Mealy TARGET: Mealy }\\nMAIN { INPUTS { r; } OUTPUTS { w_a; } GUARANTEE { G (r -> w_a); } }\\n' > \"$d/s.tlsf\" && ${TAU_RUN} import-tlsf \"$d/s.tlsf\"; r=$?; rm -rf \"$d\"; exit $r"
	"a TLSF signal bears a name Tau keeps for its own streams[^\n]*\\(name=w_a\\)"
	FAIL_REGEX "w_a : bv" REQUIRES hostfs)
add_raw_repl_test(tlsf_import-output_is_input_refused
	"d=$(mktemp -d) && cp \"${CMAKE_SOURCE_DIR}/tests/syntcomp/delay.tlsf\" \"$d/s.tlsf\" && ${TAU_RUN} import-tlsf \"$d/s.tlsf\" -o \"$d/./s.tlsf\" 2>&1; echo \"exit=$?\"; cmp \"$d/s.tlsf\" \"${CMAKE_SOURCE_DIR}/tests/syntcomp/delay.tlsf\" && echo unchanged; rm -rf \"$d\""
	"the output path is the input path.*exit=1\nunchanged" NO_FAIL_REGEX REQUIRES hostfs)
if(NOT EMSCRIPTEN AND NOT WIN32)
	add_raw_repl_test(tlsf_import-stdin_is_output_refused
		"d=$(mktemp -d) && cp \"${CMAKE_SOURCE_DIR}/tests/syntcomp/delay.tlsf\" \"$d/s.tlsf\" && ${TAU_RUN} import-tlsf - -o \"$d/s.tlsf\" < \"$d/s.tlsf\" 2>&1; echo \"exit=$?\"; cmp \"$d/s.tlsf\" \"${CMAKE_SOURCE_DIR}/tests/syntcomp/delay.tlsf\" && echo unchanged; rm -rf \"$d\""
		"the output path is the input path.*exit=1\nunchanged" NO_FAIL_REGEX REQUIRES hostfs)
endif()

# TLSF declares disjoint inputs and outputs: a signal in both is refused,
# naming it
add_raw_repl_test(tlsf_import-input_and_output_refused
	"d=$(mktemp -d) && printf 'INFO { SEMANTICS: Mealy TARGET: Mealy }\\nMAIN { INPUTS { a; } OUTPUTS { a; g; } GUARANTEE { G (a -> g); } }\\n' > \"$d/s.tlsf\" && ${TAU_RUN} import-tlsf \"$d/s.tlsf\"; r=$?; rm -rf \"$d\"; exit $r"
	"a TLSF signal is declared both as an input and as an output \\(name=a\\)"
	FAIL_REGEX "a : bv" REQUIRES hostfs)

add_raw_repl_test(tlsf_import-undeclared_signal_refused
	"d=$(mktemp -d) && printf 'INFO { SEMANTICS: Mealy TARGET: Mealy }\\nMAIN { INPUTS { r; } OUTPUTS { g; } GUARANTEE { G z; } }\\n' > \"$d/s.tlsf\" && ${TAU_RUN} import-tlsf \"$d/s.tlsf\"; r=$?; rm -rf \"$d\"; exit $r"
	"names a signal that is neither an input nor an output \\(name=z\\)" NO_FAIL_REGEX REQUIRES hostfs)

add_raw_repl_test(tlsf_import-no_file_usage
	"${TAU_RUN} import-tlsf"
	"Usage: tau import-tlsf <spec.tlsf>" NO_FAIL_REGEX)

# MSYS bash on Windows hands tau the path under its own root, C:/Program Files/Git.
add_raw_repl_test(tlsf_import-unwritable_output
	"${TAU_RUN} import-tlsf ${CMAKE_SOURCE_DIR}/tests/syntcomp/delay.tlsf -o /nonexistent-tau-dir/s.tau"
	"Cannot write file: [^\n]*/nonexistent-tau-dir/s.tau" NO_FAIL_REGEX REQUIRES hostfs)

# The converted spec goes to standard output: a refused write (a full disk
# here) is reported and ends the run with status 1, not 0
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND NOT EMSCRIPTEN)
	add_raw_repl_test(tlsf_import-stdout_write_failure
		"[ -w /dev/full ] || exit 77; ${TAU_RUN} import-tlsf ${CMAKE_SOURCE_DIR}/tests/syntcomp/delay.tlsf > /dev/full 2>/dev/null; echo exit=$?; ${TAU_RUN} import-tlsf ${CMAKE_SOURCE_DIR}/tests/syntcomp/delay.tlsf 2>&1 > /dev/full | grep -c 'Cannot write to standard output'"
		"exit=1\n1" NO_FAIL_REGEX REQUIRES hostfs)
	if(TEST test_repl-tlsf_import-stdout_write_failure)
		set_tests_properties(test_repl-tlsf_import-stdout_write_failure PROPERTIES SKIP_RETURN_CODE 77)
	endif()
endif()

# `||`, `true` and `false` become Tau's ||, T and F; g = 1 meets the
# guarantee whatever r is, and so does g = !r
add_raw_repl_test(tlsf_import-or_true_false
	"d=$(mktemp -d) && printf 'INFO { SEMANTICS: Mealy TARGET: Mealy }\\nMAIN { INPUTS { r; } OUTPUTS { g; } GUARANTEE { G (r || g); true; !false; } }\\n' > \"$d/s.tlsf\" && ${TAU_RUN} import-tlsf \"$d/s.tlsf\" -o \"$d/s.tau\" && cat \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\" && cat \"$d/s.aag\"; r=$?; rm -rf \"$d\"; exit $r"
	"\\(always \\(\\(r\\[t\\]:bv\\[1\\] = 1\\) \\|\\| \\(g\\[t\\]:bv\\[1\\] = 1\\)\\)\\) && T && \\(! F\\)\n.*\naag 1 1 0 1 0\n2\n[13]\n"
	REQUIRES hostfs bv ltlsynt)

# an output path that is empty is refused: nothing goes to the default
# destination under the name of a path the caller meant to give
add_raw_repl_test(tlsf_import-empty_output_path_refused
	"${TAU_RUN} import-tlsf ${CMAKE_SOURCE_DIR}/tests/syntcomp/delay.tlsf --output= 2>&1; echo \"exit=$?\""
	"exit=1" FAIL_REGEX ":= (in|out) console" REQUIRES hostfs)
