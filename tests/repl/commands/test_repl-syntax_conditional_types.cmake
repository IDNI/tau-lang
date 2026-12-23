#
# The ':' of a type beside the ':' of a conditional `a ? b : c`
#

include(add_repl_test)

# Without brackets a conditional means what it means with them: the first ':' after
# the '?' that no type follows is its own. The second command is the control.
foreach(_case
	"constant|q:bv[2], r:bv[2]|q = {1}:bv[2]|r = {2}:bv[2]|r = {3}:bv[2]"
	"variable|q:bv[2], r:bv[2], x:bv[2]|q = 0|r = x:bv[2]|r = {3}"
	"one_and_zero|q:sbf, r:sbf, s:sbf|q = 0|r = 1:sbf|s = 0:sbf"
	"point|q:f16, r:f16|q = {1.0}:f16|r = {2.0}:f16|r = {3.0}:f16"
	"no_type|q:sbf, r:sbf, s:sbf|q = 0|r = 1|s = 0")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _vars)
	list(GET _case 2 _a)
	list(GET _case 3 _b)
	list(GET _case 4 _c)
	set(_brackets "((${_a}) ? (${_b}) : (${_c}))")
	add_repl_test(syntax-conditional_with_a_type_${_name}
		"valid all ${_vars} ((${_a} ? ${_b} : ${_c}) <-> ${_brackets})"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|the type" NO_TRACE REQUIRES bv)
	add_repl_test(syntax-conditional_with_a_type_${_name}_with_brackets
		"valid all ${_vars} (${_brackets} <-> ${_brackets})"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|the type" NO_TRACE REQUIRES bv)
endforeach()
add_repl_test(syntax-conditional_with_a_type_nested
	"valid all a:sbf, b:sbf, c:bv[2] ((a = 0 ? b = 0 ? c = {1}:bv[2] : c = {2}:bv[2] : c = {3}:bv[2]) <-> ((a = 0) ? ((b = 0) ? (c = {1}) : (c = {2})) : (c = {3})))"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|the type" NO_TRACE REQUIRES bv)
# of streams, at step 0 with the condition met: o2 is 2 there and not 3
foreach(_case "2|T|F" "3|F|T")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _o2)
	list(GET _case 1 _is)
	list(GET _case 2 _not)
	set(_at_0 "o1[0] = 0 && o2[0] = {${_o2}}")
	add_repl_test(syntax-conditional_with_a_type_of_streams_${_o2}
		"sat G(o1[t]:bv[2] = 0 ? o2[t] = {2}:bv[2] : o2[t]:bv[2] = {3}) && ${_at_0}"
		"%1: ${_is}[\r\n]" FAIL_REGEX "%1: ${_not}|rror|the type" NO_TRACE REQUIRES bv)
	add_repl_test(syntax-conditional_with_a_type_of_streams_${_o2}_with_brackets
		"sat G((o1[t]:bv[2] = 0) ? (o2[t] = {2}:bv[2]) : (o2[t]:bv[2] = {3})) && ${_at_0}"
		"%1: ${_is}[\r\n]" FAIL_REGEX "%1: ${_not}|rror|the type" NO_TRACE REQUIRES bv)
endforeach()
