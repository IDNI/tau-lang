# A type written inside a command ends with the command (a declaration keeps
# it). When a later line of the session reads the stream without a type, it is
# read as the default type, tau, and one line says so.
#

include(add_repl_test)

set(_note "o1 is read as tau here; in an earlier command it was sbf [(]declare it once, or write o1\\[0\\]:sbf[)]")

add_multiline_repl_test(stream_type_note-said "${_note}"
	"sat G (o1[t]:sbf = 0)" "n o1[0] = 0" REQUIRES sbf)
# once for a stream, whatever the lines after it read
add_multiline_repl_test(stream_type_note-said_once "${_note}"
	"sat G (o1[t]:sbf = 0)" "n o1[0] = 0" "n o1[0] = 1" "n o1[0]:sbf = 0"
	"n o1[0] = 0" REQUIRES sbf
	FAIL_REGEX "Error|is read as tau.*is read as tau")
add_multiline_repl_test(stream_type_note-names_the_last_type
	"i1 is read as tau here; in an earlier command it was bv\\[8\\]"
	"sat G (i1[t]:sbf = i1[t])" "sat G (i1[t]:bv[8] = i1[t])"
	"sat G (i1[t] = i1[t])" REQUIRES sbf bv)

# nothing to say: a declared stream, the type written again or meant, one line,
# a stream without another type before, and after a reset
add_multiline_repl_test(stream_type_note-silent_when_declared "%2: "
	"o1:sbf := out console" "sat G (o1[t]:sbf = 0)" "n o1[0] = 0"
	REQUIRES sbf FAIL_REGEX "Error|is read as")
add_multiline_repl_test(stream_type_note-silent_with_the_type "%3: "
	"sat G (o1[t]:sbf = 0)" "n o1[0]:sbf = 0" "n o1[0]:tau = 0"
	REQUIRES sbf FAIL_REGEX "Error|is read as")
add_repl_test(stream_type_note-silent_on_one_line
	"sat G (o1[t]:sbf = 0). n o1[0] = 0" "%2: " REQUIRES sbf
	FAIL_REGEX "Error|is read as")
add_multiline_repl_test(stream_type_note-silent_for_another_stream "%2: "
	"sat G (o1[t]:sbf = 0)" "n o2[0] = 0" REQUIRES sbf
	FAIL_REGEX "Error|is read as")
add_multiline_repl_test(stream_type_note-silent_after_reset "Session reset.*%1: [^\r\n]*o1\\[0\\]"
	"sat G (o1[t]:sbf = 0)" "reset" "n o1[0] = 0" REQUIRES sbf
	FAIL_REGEX "Error|is read as")
