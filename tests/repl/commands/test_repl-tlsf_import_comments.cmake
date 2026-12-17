#
# `tau import-tlsf` reads the comments of TLSF: `//` to the end of the line,
# and block comments, which nest. Each case matches the whole output, the
# two declarations of the fixture (input r, output g), the formula and the
# exit status, so a guarantee that a comment should hide, or one it should
# not, fails it, and so does a wrong or a missing declaration.
#

set(_tlsf_comment_fail
	"${TAU_REPL_DEFAULT_FAIL_REGEX}|terminate called|Assertion|Aborted|Segmentation fault")

# add_tlsf_comment_test(<name> <fixture> <formula regex>)
function(add_tlsf_comment_test name fixture formula)
	add_raw_repl_test(tlsf_import_comments-${name}
		"\"${TAU_RUN}\" import-tlsf \"${CMAKE_SOURCE_DIR}/tests/syntcomp/${fixture}\"; echo exit=$?"
		"^r : bv\\[1\\] := in console\\.\ng : bv\\[1\\] := out console\\.\n${formula}\nexit=0\n$"
		FAIL_REGEX "${_tlsf_comment_fail}" REQUIRES hostfs)
endfunction()

set(_tlsf_always_g "\\(always \\(g\\[t\\]:bv\\[1\\] = 1\\)\\)")

# `/* outer /* inner */ // */ (false);`: the second `*/` closes the outer
# comment, so the guarantee false is live
add_tlsf_comment_test(nested_then_live comment_nested_live.tlsf
	"${_tlsf_always_g} && F")

# `/* outer /* inner */ (false); // */`: false is inside the outer comment
add_tlsf_comment_test(nested_hides comment_nested_hidden.tlsf
	"${_tlsf_always_g}")

# a block comment holds any character, non-ASCII text among them
add_tlsf_comment_test(block_comment_text comment_block_text.tlsf
	"${_tlsf_always_g}")

# a line comment holds any character but a newline, a tab and non-ASCII
# text among them
add_tlsf_comment_test(line_comment_text comment_line_text.tlsf
	"${_tlsf_always_g}")

# the same file as comment_nested_hidden.tlsf with CRLF line endings, which
# the test writes, since git keeps the fixtures LF: the \r ends no comment
# and is a space elsewhere
add_raw_repl_test(tlsf_import_comments-crlf_line_endings
	"d=$(mktemp -d) && awk '{ printf \"%s\\r\\n\", $0 }' \"${CMAKE_SOURCE_DIR}/tests/syntcomp/comment_nested_hidden.tlsf\" > \"$d/crlf.tlsf\" && [ \"$(tr -dc '\\r' < \"$d/crlf.tlsf\" | wc -c)\" -eq 17 ] && \"${TAU_RUN}\" import-tlsf \"$d/crlf.tlsf\"; r=$?; rm -rf \"$d\"; echo exit=$r"
	"^r : bv\\[1\\] := in console\\.\ng : bv\\[1\\] := out console\\.\n${_tlsf_always_g}\nexit=0\n$"
	FAIL_REGEX "${_tlsf_comment_fail}" REQUIRES hostfs)

# a line comment on the last line of a file without a newline
add_tlsf_comment_test(line_comment_at_end comment_line_at_end.tlsf
	"${_tlsf_always_g}")

# a TITLE and a DESCRIPTION with non-ASCII text
add_tlsf_comment_test(info_non_ascii info_non_ascii.tlsf
	"${_tlsf_always_g}")
