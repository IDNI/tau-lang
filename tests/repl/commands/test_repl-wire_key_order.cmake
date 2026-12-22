#
# A wire literal of a tuple stream is checked in written order: the first
# unknown key, and the first missing member in declared order, are named
# whatever names the session met before (the primer, the first line of a
# case), and a refused row is named with its time point, for a row that
# does not parse as for one that does not fit the type.
#
# Each case copies one row with `run 1 steps o[0]=i[0]` and pins the two
# error lines whole: the key error, then the row. The other key's name, a
# second refusal, or a crash fails the case. No case is a control: before,
# the second line (the row) was missing for a row that does not parse, and
# the key named followed the session for one that does not fit the type.
#
function(wire_key_order_case name primer type row key_error row_error wrong)
	add_multiline_repl_test(${name}
		"${key_error}\r?\n${row_error}\r?\n"
		"${primer}" "type P=${type}" "i:P := in console"
		"o:P := out console" "run 1 steps o[0]=i[0]" "${row}" "q"
		FAIL_REGEX "Assert|Segmentation|terminate called|Abort|${wrong}|row is refused.*row is refused"
		TIMEOUT 30
		REQUIRES sbf)
endfunction()

# Two unknown keys: y is named, the first written (before: z after `z`).
foreach(_primer T z)
	wire_key_order_case(wire_key_order-unknown_key-${_primer} "${_primer}"
		"{a:sbf}" "{y:\"0\",z:\"1\"}"
		"ADT wire: unknown key \\(name=y path=\\)"
		"ADT wire: the row is refused \\(value={y:\"0\",z:\"1\"} time point=0\\)"
		"name=z")
endforeach()
# Two missing members: c is named, the first declared (before: d after `d`).
foreach(_primer T d)
	wire_key_order_case(wire_key_order-missing_key-${_primer} "${_primer}"
		"{b:sbf,c:sbf,d:sbf}" "{b:\"0\"}"
		"ADT wire: missing key \\(name=c path=\\)"
		"ADT wire: the row is refused \\(value={b:\"0\"} time point=0\\)"
		"name=d")
endforeach()
# A row that does not parse names the row as well (before: the duplicate
# key alone).
wire_key_order_case(wire_key_order-duplicate_key_names_the_row T
	"{a:sbf}" "{a:\"0\",a:\"1\"}"
	"ADT wire: duplicate key \\(name=a\\)"
	"ADT wire: the row is refused \\(value={a:\"0\",a:\"1\"} time point=0\\)"
	"NO_SUCH_TEXT")
