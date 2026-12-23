# tau_repl_whole_verdicts(<out> <regex>)
#
# Sets <out> to the pass pattern <regex> with every verdict in it ending its
# line, where the verdict ends the pattern, an alternative or a group, or
# stands before `.*`. Without the line end `: T` also matches a warning (`a
# part with no future temporal operator: Tau reads it at step 0 only`), and
# `%1: F` a normal form that starts with the operator F. A verdict followed by
# anything else stays as written: a pattern that means the start of a longer
# text goes on with it (`: F [(]`).
function(tau_repl_whole_verdicts out regex)
	string(REGEX REPLACE ": ([TF])(\\||\\)|\\.\\*|$)" ": \\1[\r\n]\\2" regex
		"${regex}")
	set(${out} "${regex}" PARENT_SCOPE)
endfunction()

# tau_repl_has_empty_branch(<out> <regex>)
#
# An unescaped `||`, or a `|` at an end of a regex or of a group, is an empty
# branch, which matches any output. An escaped character and a bracket group
# each match one character, so an `x` stands for them: `(1[0-9]|2[0-9])` has
# no empty branch.
function(tau_repl_has_empty_branch out regex)
	string(REPLACE "\\\\" "x" _branches "${regex}")
	foreach(_escaped "\\|" "\\(" "\\)" "\\[" "\\]")
		string(REPLACE "${_escaped}" "x" _branches "${_branches}")
	endforeach()
	string(REGEX REPLACE "\\[[^]]*\\]" "x" _branches "${_branches}")
	if(_branches MATCHES "^\\||\\|$|\\|\\||\\(\\||\\|\\)")
		set(${out} TRUE PARENT_SCOPE)
	else()
		set(${out} FALSE PARENT_SCOPE)
	endif()
endfunction()
