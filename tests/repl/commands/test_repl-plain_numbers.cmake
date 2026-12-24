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
# also where its letters are an operator: the operator over a number has a space.
# Read as `G (2 = x)`, the first of these was x = 2.
add_repl_test(plain_numbers-name_after_G "n G2:bv[8] = x"
	"%1: (x:bv.8. = G2|G2:bv.8. = x)[\r\n]" FAIL_REGEX "{ 2 }|rror" NO_TRACE REQUIRES bv)
add_repl_test(plain_numbers-operator_over_a_number "n G 2:bv[8] = x"
	"%1: x = { 2 }:bv.8." FAIL_REGEX "G2|rror" NO_TRACE REQUIRES bv)
add_repl_test(plain_numbers-operator_over_a_name_with_a_number "n GG2:bv[8] = x"
	"%1: (always )?(x:bv.8. = G2|G2:bv.8. = x)[\r\n]" FAIL_REGEX "{ 2 }|rror" NO_TRACE REQUIRES bv)
foreach(_name G2 H12 O3 G007)
	add_repl_test(plain_numbers-name_${_name} "sat ex ${_name}:sbf ${_name} = 1"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|no constant|free variable" NO_TRACE)
	add_repl_test(plain_numbers-name_${_name}_is_one_value
		"sat ex ${_name}:sbf (${_name} = 1 && ${_name}' = 1)"
		"%1: F[\r\n]" FAIL_REGEX "%1: T|rror|no constant|free variable" NO_TRACE)
endforeach()
add_repl_test(plain_numbers-name_of_a_parameter "f(G2:sbf) := G2 = 0. sat f(0)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|no constant" NO_TRACE)
add_repl_test(plain_numbers-name_in_a_constant "valid { ex G2:sbf G2 = 1 }:tau = 1"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|no constant" NO_TRACE)
# Names of more letters. since, until, release and trigger stand between two
# formulas, so they never took a number that follows.
foreach(_name historically2 always12 sometimes3 once4 since2 until2 release2 trigger2)
	add_repl_test(plain_numbers-name_${_name}
		"set charvar off. sat ex ${_name}:sbf ${_name} = 1"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|no constant|free variable" NO_TRACE)
endforeach()
# G0 and G1 stay the operator over a truth value, unless a quantifier binds them.
add_repl_test(plain_numbers-operator_over_the_top "n G1 = 0" "%1: F[\r\n]"
	FAIL_REGEX "%1: T|G1|rror" NO_TRACE)
add_repl_test(plain_numbers-bound_name_with_a_1 "sat ex G1:sbf G1 = 0" "%1: T[\r\n]"
	FAIL_REGEX "%1: F|rror" NO_TRACE)
# The message quotes the point that was typed, not the mark the parser is given.
add_repl_test(plain_numbers-stray_point_is_quoted "x = 0 0.5"
	"Unexpected '\\.' at 1:8 \\(8\\): x = 0 0\\.[\r\n]" NO_FAIL_REGEX)
# With whole words for names an operator's letter within a word is a letter where a
# term stands, and an operator where a formula begins.
add_multiline_repl_test(plain_numbers-word_of_operator_letters "%1: SO2 = 1[\r\n]"
	"set charvar off" "n SO2 = 1")
add_multiline_repl_test(plain_numbers-word_in_a_term "%1: x = HO2&y[\r\n]"
	"set charvar off" "n x = HO2 & y")
add_multiline_repl_test(plain_numbers-word_in_a_product "%1: \\(HO2\\)&x = 1[\r\n]"
	"set charvar off" "n x HO2 = 1")
add_repl_test(plain_numbers-operator_over_a_marked_name "n GG2 = x" "%1: G2 = x[\r\n]")
# A letter that stands between two formulas is a name with its number too.
add_repl_test(plain_numbers-name_after_since "n y = G3 S U2:bv[8] = x"
	"%1: y = G3 S x:bv\\[8\\] = U2[\r\n]")
add_repl_test(plain_numbers-name_after_a_letter "n x = z S aU2:bv[8] = y"
	"%1: x = z S y:bv\\[8\\] = aU2[\r\n]")
# A stream with such a name is declared with its type.
foreach(_name oG2 doorH2 iS3)
	add_repl_test(plain_numbers-declared_stream_${_name}
		"${_name}:bv[8] := out console. n G (${_name}[t] = { 1 }:bv[8])"
		"%1: always ${_name}\\[t\\]:bv\\[8\\] = \\{ 1 \\}:bv\\[8\\][\r\n]")
endforeach()
add_repl_test(plain_numbers-declared_stream_GG2
	"GG2:bv[8] := out console. n G (GG2[t] = { 1 }:bv[8])"
	"%1: always \\(GG2\\[t\\]:bv\\[8\\]\\) = \\{ 1 \\}:bv\\[8\\][\r\n]")
# A type and a constant with such a name, beside a conditional.
add_repl_test(plain_numbers-type_beside_a_conditional
	"type H2 = { a: bv[8], b: bv[8] }. p : H2 := in console. n a = 0 ? b = 0 : b = 0"
	"%1: b = 0[\r\n]")
add_repl_test(plain_numbers-constant_beside_a_conditional
	"sat (<: G2>:sbf = 0) ? 1 = 1 : 1 = 1" "%1: T[\r\n]")
add_repl_test(plain_numbers-until_over_a_number "n x:bv[8] = y U 2:bv[8] = y"
	"%1: y:bv\\[8\\] = x U y = \\{ 2 \\}:bv\\[8\\][\r\n]")
# The formula and the pattern read the name alike.
add_repl_test(plain_numbers-name_in_a_pattern
	"s G2:bv[8] = x && y = 0 [G2:bv[8] = x / T]" "%1: y = 0[\r\n]")
add_repl_test(plain_numbers-name_after_a_tight_colon
	"n a = 0 ? b = 0 : G2 = 0. n (%1) <-> (a = 0 ? b = 0: G2 = 0)" "%2: T[\r\n]")
# A value of an option that begins like such a name.
add_repl_test(plain_numbers-option_value "set nlang-model O3-mini. get nlang-model"
	"nlang-model: *O3-mini")
# A name that a quantifier binds is that variable, whatever it starts with. Without
# a quantifier `Gun = 1` stays `G (un = 1)`.
foreach(_name Gun Hash Op alwaysOn sometimesUp onceMore historicallyOn untilNow Sink)
	add_multiline_repl_test(bound_name-${_name} "%1: T[\r\n]"
		"set charvar off" "sat ex ${_name}:sbf (${_name} = 1 && ${_name} != 0)"
		FAIL_REGEX "%1: F|rror|free variable")
	add_multiline_repl_test(bound_name-${_name}_for_all "%1: F[\r\n]"
		"set charvar off" "sat all x:sbf, ${_name}:sbf ${_name} = x"
		FAIL_REGEX "%1: T|rror|free variable")
endforeach()
add_repl_test(bound_name-after_the_setting_on_one_line
	"set charvar off. sat ex Gun:sbf Gun = 1"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|free variable" NO_TRACE)
add_multiline_repl_test(bound_name-under_an_operator "%1: F[\r\n]"
	"set charvar off"
	"sat G (ex Hash:sbf (o1[t]:sbf = Hash && Hash = 1)) && F o1[t]:sbf = 0"
	FAIL_REGEX "%1: T|rror|free variable")
add_multiline_repl_test(bound_name-right_behind_an_operator "%1: F[\r\n]"
	"set charvar off" "sat ex Hash:sbf (GHash = 1 && Hash = 0)"
	FAIL_REGEX "%1: T|rror|free variable")
add_repl_test(bound_name-free_name_stays_an_operator "set charvar off. n Gun = 1"
	"%1: (always )?un = 1" FAIL_REGEX "Gun = 1[\r\n]*$|rror" NO_TRACE)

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

# A constant without a type as the argument of a predicate has the type of the
# parameter, as a bare 0 has. The second command writes the types.
foreach(_case
	"less|f(x:bv[8]) := x < 5.|f(2)|f({2}:bv[8])|T"
	"not_less|f(x:bv[8]) := x < 5.|f(7)|f({7}:bv[8])|F"
	"braces|f(x:bv[8]) := x < {5}.|f({2})|f({2}:bv[8])|T"
	"sum|f(x:bv[8]) := x < 5.|f(2 + 2)|f({2}:bv[8] + {2}:bv[8])|T"
	"sum_not_less|f(x:bv[8]) := x < 5.|f(2 + 3)|f({2}:bv[8] + {3}:bv[8])|F"
	"point|f(x:f16) := x < 0.5.|f(0.25)|f({0.25}:f16)|T"
	"two_types|h(a:bv[8], b:bv[4]) := a + 14 = 0 && b + 14 = 0.|h(2, 2)|h({2}:bv[8], {2}:bv[4])|F"
	"two_types_met|h(a:bv[8], b:bv[4]) := a + 14 = 16 && b + 14 = 0.|h(2, 2)|h({2}:bv[8], {2}:bv[4])|T"
	"beside_zero|h(a:bv[8], b:bv[4]) := a = 2 && b = 0.|h(2, 0)|h({2}:bv[8], 0:bv[4])|T"
	"element|f(x:sbf) := x = {a}.|f({a})|f({a}:sbf)|T"
	"type_of_the_body|f(x) := x < {5}:bv[8].|f(2)|f({2}:bv[8])|T"
	"recurrence|f[0](x:bv[8]) := x = 2. f[n](x:bv[8]) := f[n-1](x).|f[2](2)|f[2]({2}:bv[8])|T"
	"in_a_body|f(x:bv[8]) := x < 5. g(y:bv[8]) := f(2) && y = 3.|g(3)|g({3}:bv[8])|T"
	"body_alone|f(x:bv[8]) := x < 5. g(y:bv[8]) := f(2).|g(9)|g({9}:bv[8])|T"
	"both_calls|f(x:bv[8]) := x < 5. g(y:bv[4]) := y > 1:bv[4]'.|(f(2) && g(2))|(f({2}:bv[8]) && g({2}:bv[4]))|T")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _definition)
	list(GET _case 2 _bare)
	list(GET _case 3 _typed)
	list(GET _case 4 _is)
	string(REGEX REPLACE "^T$" "F" _not "${_is}")
	if(_is STREQUAL "F")
		set(_not "T")
	endif()
	add_repl_test(plain_numbers-argument_${_name} "${_definition} n ${_bare}"
		"%1: ${_is}[\r\n]" FAIL_REGEX "%1: ${_not}|rror|Unable" NO_TRACE REQUIRES bv)
	# (the definitions keep to braces, so that the control needs nothing new)
	string(REGEX REPLACE "([ (])([2-9]|1[0-9])([ .)])" "\\1{\\2}\\3" _definition "${_definition}")
	string(REPLACE "0.5." "{0.5}." _definition "${_definition}")
	string(REPLACE "f(2)" "f({2}:bv[8])" _definition "${_definition}")
	string(REPLACE "f({2}) " "f({2}:bv[8]) " _definition "${_definition}")
	string(REPLACE "f({2})." "f({2}:bv[8])." _definition "${_definition}")
	add_repl_test(plain_numbers-argument_${_name}_with_types "${_definition} n ${_typed}"
		"%1: ${_is}[\r\n]" FAIL_REGEX "%1: ${_not}|rror|Unable" NO_TRACE REQUIRES bv)
endforeach()
add_repl_test(plain_numbers-argument_in_a_constant
	"f(x:bv[8]) := x < 5. valid { f(2) }:tau = 1" "%1: T[\r\n]"
	FAIL_REGEX "%1: F|rror|Unable" NO_TRACE REQUIRES bv)
# what the parameter's type does not hold, and a parameter that has no type to give
add_repl_test(plain_numbers-argument_too_wide "f(x:bv[2]) := x = 0. n f(5)"
	"the value does not fit in the width" FAIL_REGEX "%1:" NO_TRACE REQUIRES bv)
add_repl_test(plain_numbers-argument_of_another_type "f(x:bv[8]) := x = 0. n f({5}:bv[4])"
	"argument of type bv\\[4\\]" FAIL_REGEX "%1:" NO_TRACE REQUIRES bv)
add_repl_test(plain_numbers-argument_of_type_tau "f(x) := x = 0. n f(5)"
	"The number 5 is no constant of type tau" FAIL_REGEX "%1:" NO_TRACE)
# `3/4` reads as a term, but `{3/4}` beside a value of qlt is a constant of that type, also
# where each width is kept
foreach(_case IN ITEMS "less|sat {1/2}:qlt < {3/4}|T" "greater|sat {3/4} < {1/2}:qlt|F"
	"equal|valid {1/2}:qlt = {2/4}|T" "stream|sat G(o1[t]:qlt = {1/2})|T")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _question)
	list(GET _case 2 _is)
	foreach(_mode IN ITEMS on off)
		add_multiline_repl_test(plain_numbers-quotient_in_braces_${_name}_overflow_${_mode}
			"%1: ${_is}[\r\n]" STDIN "overflow ${_mode}\\n${_question}\\nq\\n"
			FAIL_REGEX "not determined|rror|Unable")
	endforeach()
endforeach()
