#
# Type inference of a cast operand (src/ba_types_inference.tmpl.h): the
# operand is typed from its own leaves, apart from the atom around the cast;
# a leaf annotated with a bare family takes the width of the cast, and a
# cast of a bare family is completed only by an operand of that family.
#

include(add_repl_test)

add_repl_test(type_inference_paths-bare_leaves_of_a_cast_operand
	"n (bv[8]) x:bv = y:bv[8]. n (bv[8]) {5}:bv = y:bv[8]"
	"%1: x = y[\r\n].*%2: y = [{] 5 [}]:bv\\[8\\][\r\n]")
add_repl_test(type_inference_paths-bare_constant_of_a_cast_operand_too_wide_refused
	"n (bv[2]) {5}:bv = y:bv[2]"
	"Unable to parse [{] 5 [}] as a constant of type bv\\[2\\]"
	FAIL_REGEX "%[0-9]+:")
add_repl_test(type_inference_paths-bare_cast_of_another_family_refused
	"n ((bv) x:sbf) = y:bv"
	"Incomplete type :bv in \\(bv\\) x:sbf = y:bv[.] The type needs a parameter[.]"
	FAIL_REGEX "%[0-9]+:")

# Known defect: the leaves of a cast operand of two widths are not refused;
# inference accepts the term, and the solver stops on an operation over
# bitvectors of different widths with no answer. Expected: a type error, as
# for `x:bv[4] & y:bv[2] = z:bv[4]` outside a cast.
add_repl_test(type_inference_paths-cast_operand_of_two_widths_refused
	"n (bv[8]) (x:bv[4] & y:bv[2]) = z:bv[8]"
	"Incompatible type information" FAIL_REGEX "%[0-9]+:")
if(TEST test_repl-type_inference_paths-cast_operand_of_two_widths_refused)
	set_tests_properties(test_repl-type_inference_paths-cast_operand_of_two_widths_refused
		PROPERTIES WILL_FAIL TRUE)
endif()
