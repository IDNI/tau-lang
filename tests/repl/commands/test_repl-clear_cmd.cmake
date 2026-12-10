#
# clear command
#
# `clear` emits terminal control sequences rather than text, and on a pipe it
# emits nothing, so the case checks that the REPL reads it without an error and
# goes on to the next command: the regex is the output of `version`, which
# starts a line, where the welcome banner names the framework mid-line.
#

include(add_repl_test)

add_multiline_repl_test(clear_cmd
	"(^|\n)Tau Language Framework version[^\n]*\nalgebras: "
	STDIN "clear\\nversion\\nq\\n")
