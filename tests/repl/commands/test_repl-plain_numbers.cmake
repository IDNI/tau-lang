#
# Numbers without braces: 5, 255:bv[8] and 0.5 are {5}, {255}:bv[8] and {0.5}
#

include(add_repl_test)

# Each case is asked without braces and, as the control, with them.
foreach(_case
	"equation|n x:bv[8] = 5|n x:bv[8] = {5}|x = { 5 }:bv.8."
	"digits|n x:bv[8] = 255 - 5|n x:bv[8] = {255} - {5}|x = { 250 }:bv.8."
	"typed|n x = 5:bv[8]|n x = {5}:bv[8]|x = { 5 }:bv.8."
	"alone|n 2:bv[8] + 3|n {2}:bv[8] + {3}|{ 5 }:bv.8."
	"division|n x:bv[8] = 6/3|n x:bv[8] = {6}/{3}|x = { 2 }:bv.8."
	"shift|n {1}:bv[8] << 2|n {1}:bv[8] << {2}|{ 4 }:bv.8."
	"complement|n x:bv[8] = 5'|n x:bv[8] = {5}'|x = { 250 }:bv.8."
	"zeros|n x:bv[8] = 007|n x:bv[8] = {007}|x = { 7 }:bv.8."
	"cast|n x = (bv[8]) 5:bv[4]|n x = (bv[8]) {5}:bv[4]|x = { 5 }:bv.8."
	"point|n x:f16 = 0.5|n x:f16 = {0.5}|x = { 0.5 }:f16"
	"point_sum|n 1.5:f16 + 0.25|n {1.5}:f16 + {0.25}|{ 1.75 }:f16"
	"signed|n x:int[8] = 5|n x:int[8] = {5}|x = { 5 }:int.8."
	"signed_difference|n x:int[8] = 2 - 5|n x:int[8] = {2} - {5}|x = { -3 }:int.8."
	"type_after|n x = 5 && x:bv[8] = 6|n x = {5} && x:bv[8] = {6}|F[\r\n]"
	"type_before|n x:bv[8] = 6 && x = 5|n x:bv[8] = {6} && x = {5}|F[\r\n]"
	"order|sat ex x:bv[8] (3 < x && x < 5)|sat ex x:bv[8] ({3} < x && x < {5})|T[\r\n]"
	"order_none|sat ex x:bv[8] (4 < x && x < 5)|sat ex x:bv[8] ({4} < x && x < {5})|F[\r\n]"
	"function|f(x:bv[8]):bv[8] := x + 5. n f(2)|f(x:bv[8]):bv[8] := x + {5}. n f({2})|{ 7 }:bv.8."
	"function_point|f(x:f16) := x < 0.5. n f(0.25:f16)|f(x:f16) := x < {0.5}. n f({0.25}:f16)|T[\r\n]"
	"recurrence|f[0](x:bv[8]):bv[8] := x. f[n](x:bv[8]):bv[8] := f[n-1](x) + 2. n f[3](0)|f[0](x:bv[8]):bv[8] := x. f[n](x:bv[8]):bv[8] := f[n-1](x) + {2}. n f[3](0)|{ 6 }:bv.8."
	"stream|sat (G o1[t]:bv[8] > 5) && (F o1[t] = 5)|sat (G o1[t]:bv[8] > {5}) && (F o1[t] = {5})|F[\r\n]"
	"rational|sat ex x:qlt (x = 5 && x < 5.5)|sat ex x:qlt (x = {5} && x < {5.5})|T[\r\n]"
	"quotient|sat ex x:qlt (x = 1/2 && x = 0.5)|sat ex x:qlt (x = {1/2} && x = {0.5})|T[\r\n]"
	"quotient_order|sat ex x:qlt (10/4 < x && x < 5/2)|sat ex x:qlt ({10/4} < x && x < {5/2})|F[\r\n]"
	"commands|n x:bv[8] = 5. n y:bv[8] = 6.|n x:bv[8] = {5}. n y:bv[8] = {6}.|x = { 5 }:bv.8..*%2: y = { 6 }:bv.8.")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _bare)
	list(GET _case 2 _braces)
	list(GET _case 3 _value)
	add_repl_test(plain_numbers-${_name} "${_bare}" "%1: ${_value}"
		FAIL_REGEX "rror|Unable|refused" NO_TRACE REQUIRES bv)
	add_repl_test(plain_numbers-${_name}_with_braces "${_braces}" "%1: ${_value}"
		FAIL_REGEX "rror|Unable|refused" NO_TRACE REQUIRES bv)
endforeach()

# in a run, and beside its number of steps
add_repl_test(plain_numbers-run "run 2 steps G o1[t]:bv[8] = 5"
	"o1\\[0\\] := 5[\r\n].*o1\\[1\\] := 5[\r\n]" FAIL_REGEX "o1\\[2\\]|rror" NO_TRACE REQUIRES bv)
add_repl_test(plain_numbers-run_with_braces "run 2 steps G o1[t]:bv[8] = {5}"
	"o1\\[0\\] := 5[\r\n].*o1\\[1\\] := 5[\r\n]" FAIL_REGEX "o1\\[2\\]|rror" NO_TRACE REQUIRES bv)
# within a constant, where any '.' ends a definition but the one in a number
add_repl_test(plain_numbers-in_a_constant
	"valid { G o1[t]:bv[8] = 5 }:tau = { G o1[t]:bv[8] = {5} }:tau"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|Unable" NO_TRACE REQUIRES bv)
add_repl_test(plain_numbers-definition_in_a_constant
	"valid { f(x:f16) := x < 0.5. G f(o1[t]) }:tau = { G o1[t]:f16 < {0.5} }:tau"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|Unable" NO_TRACE REQUIRES bv)
# an option takes the number as it did
add_repl_test(plain_numbers-option "set gc-growth-factor 1.25. get gc-growth-factor"
	"gc-growth-factor: +1.25" FAIL_REGEX "rror" NO_TRACE)
# a word that ends in digits is a name
add_repl_test(plain_numbers-name "n x5:bv[8] = 6" "%1: x5 = { 6 }:bv.8." NO_FAIL_REGEX NO_TRACE REQUIRES bv)

# A number of a type without numbers, or for which no type is written
add_repl_test(plain_numbers-no_type "n x = 5"
	"The number 5 is no constant of type tau, the type of a term for which none is written: write one, as in 5:bv\\[8\\]"
	FAIL_REGEX "%1:|Syntax Error" NO_TRACE)
add_repl_test(plain_numbers-sbf "n x:sbf = 5"
	"The number 5 is no constant of type sbf, whose only numbers are 0 and 1"
	FAIL_REGEX "%1:|Syntax Error" NO_TRACE)
add_repl_test(plain_numbers-too_wide "n x:bv[2] = 5"
	"the value does not fit in the width" FAIL_REGEX "%1:" NO_TRACE REQUIRES bv)
add_repl_test(plain_numbers-quotient_by_zero "sat ex x:qlt x = 3/0"
	"Unable to parse { 3/0 } as a constant of type qlt" FAIL_REGEX "%1:" NO_TRACE)
add_repl_test(plain_numbers-negative "n x:int[8] = -3"
	"hint: a negative number is written in braces: { -3 }:int\\[8\\]"
	FAIL_REGEX "%1:" NO_TRACE REQUIRES bv)
# A product with a number needs its sign: what a slip of the pen leaves is no product
foreach(_case "before_a_name|n x:bv[8] = 5y" "two|n x:bv[8] = 5 6" "after_a_term|n x:bv[8] 5 = 0"
	"before_a_term|n 5 x:bv[8] = 0" "command|runn 2 steps o1[t]:sbf = 0"
	"steps|run 2 stepss o1[t]:sbf = 0")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _input)
	add_repl_test(plain_numbers-no_product_${_name} "${_input}" "Syntax Error"
		FAIL_REGEX "%1:" NO_TRACE)
endforeach()
add_repl_test(plain_numbers-product "n x:bv[8] = 5 & 6 & 7'" "%1: x:bv.8. = 0" FAIL_REGEX "rror" NO_TRACE REQUIRES bv)
add_repl_test(plain_numbers-product_with_braces "n x:bv[8] = {5} & {6} & {7}'"
	"%1: x:bv.8. = 0" FAIL_REGEX "rror" NO_TRACE REQUIRES bv)
add_repl_test(plain_numbers-option_without_set "ltl-timeout 30"
	"`ltl-timeout` is not a command|Syntax Error" FAIL_REGEX "%1:" NO_TRACE)
