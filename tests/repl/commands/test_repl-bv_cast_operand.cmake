# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
#
# A constant in the operand of a cast takes the type of its sibling, not
# the cast type: {8} in (bv[8]) (i1[t] >> {8}) is a bv[16].
#

include(add_repl_test)

set(TF "${CMAKE_SOURCE_DIR}/tests/integration/test_files")
set(BV16 "${TF}/bv16-g48-length_4.in")

add_repl_test(bv_cast_operand-shr
	"i1:bv[16] := in file(\\\"${BV16}\\\"). o1:bv[8] := out console. run 4 steps always o1[t] = (bv[8]) (i1[t] >> {8})."
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := \\{ 1 \\}[\r\n].*o1\\[2\\] := 18[\r\n].*o1\\[3\\] := 255[\r\n]" REQUIRES hostfs bv)
add_repl_test(bv_cast_operand-add
	"i1:bv[16] := in file(\\\"${BV16}\\\"). o1:bv[8] := out console. run 4 steps always o1[t] = (bv[8]) (i1[t] + {8})."
	"o1\\[0\\] := 8[\r\n].*o1\\[1\\] := 8[\r\n].*o1\\[2\\] := 60[\r\n].*o1\\[3\\] := 7[\r\n]" REQUIRES hostfs bv)
add_repl_test(bv_cast_operand-and
	"i1:bv[16] := in file(\\\"${BV16}\\\"). o1:bv[8] := out console. run 4 steps always o1[t] = (bv[8]) (i1[t] & {255})."
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := 0[\r\n].*o1\\[2\\] := 52[\r\n].*o1\\[3\\] := 255[\r\n]" REQUIRES hostfs bv)
add_repl_test(bv_cast_operand-shl
	"i1:bv[16] := in file(\\\"${BV16}\\\"). o1:bv[8] := out console. run 4 steps always o1[t] = (bv[8]) (i1[t] << {4})."
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := 0[\r\n].*o1\\[2\\] := 64[\r\n].*o1\\[3\\] := 240[\r\n]" REQUIRES hostfs bv)
add_repl_test(bv_cast_operand-nested_cast
	"i1:bv[32] := in file(\\\"${BV16}\\\"). o1:bv[8] := out console. run 4 steps always o1[t] = (bv[8]) ((bv[16]) i1[t] >> {8})."
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := \\{ 1 \\}[\r\n].*o1\\[2\\] := 18[\r\n].*o1\\[3\\] := 255[\r\n]" REQUIRES hostfs bv)

# A cast beside typed arithmetic leaves the arithmetic its own type.
add_repl_test(bv_cast_operand-beside_add
	"o1:bv[8] := out console. run 3 steps o1[0] = 0 && always ([t > 0] -> o1[t] = o1[t-1] + {1} && o1[t] = (bv[8]) o1[t])."
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := \\{ 1 \\}[\r\n].*o1\\[2\\] := 2[\r\n]" REQUIRES bv)
add_repl_test(bv_cast_operand-beside_shr
	"o1:bv[8] := out console. run 1 steps (o1[0] = o1[0] >> {1} && o1[0] = (bv[8]) o1[0])."
	"o1\\[0\\] := 0[\r\n]" REQUIRES bv)
add_repl_test(bv_cast_operand-beside_add_in_rule
	"o1:bv[8] := out console. advance() := o1[t] = o1[t-1] + {1} && o1[t] = (bv[8]) o1[t]. run 3 steps o1[0] = 0 && always ([t > 0] -> advance())."
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := \\{ 1 \\}[\r\n].*o1\\[2\\] := 2[\r\n]" REQUIRES bv)

add_repl_test(bv_cast_operand-untyped_arith
	"o1 := out console. run 1 steps always ([t > 0] -> o1[t] = o1[t-1] + o1[t-1])."
	"has no arithmetic operations" NO_FAIL_REGEX)
# Nothing types x and y, so the error names the missing type.
add_repl_test(bv_cast_operand-untyped_names
	"n x + y = 0"
	"No type found for x\\+y, so it takes the default type[.] The type :tau has no arithmetic operations" NO_FAIL_REGEX)
# A type that the user wrote is named alone.
add_repl_test(bv_cast_operand-written_type_without_arith
	"n x:tau + y = 0"
	"The type :tau has no arithmetic operations" FAIL_REGEX "No type found")

# The class of an operator takes its type from outside the operator.
add_repl_test(bv_cast_operand-type_from_outside
	"n x + y = {1}:bv[8]"
	"(x\\+y|y\\+x) = \\{ 1 \\}:bv\\[8\\]" FAIL_REGEX "No type found" REQUIRES bv)
add_repl_test(bv_cast_operand-type_from_outside_stream
	"o1:bv[8] := out console. run 2 steps o1[0] = 0 && always ([t > 0] -> o1[t] + o1[t-1] = {1}:bv[8])."
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := \\{ 1 \\}[\r\n]" FAIL_REGEX "No type found" REQUIRES bv)
