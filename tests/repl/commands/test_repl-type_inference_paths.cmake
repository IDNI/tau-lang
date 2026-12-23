#
# Type inference of a cast operand (src/ba_types_inference.tmpl.h): the
# operand is typed from its own leaves, apart from the atom around the cast;
# a leaf annotated with a bare family takes the width of the cast, and a
# cast of a bare family is completed only by an operand of that family.
#

include(add_repl_test)

add_repl_test(type_inference_paths-bare_leaves_of_a_cast_operand
	"n (bv[8]) x:bv = y:bv[8]. n (bv[8]) {5}:bv = y:bv[8]"
	"%1: y:bv\\[8\\] = x[\r\n].*%2: y = [{] 5 [}]:bv\\[8\\][\r\n]")
add_repl_test(type_inference_paths-bare_constant_of_a_cast_operand_too_wide_refused
	"n (bv[2]) {5}:bv = y:bv[2]"
	"Unable to parse [{] 5 [}] as a constant of type bv\\[2\\]"
	FAIL_REGEX "%[0-9]+:")
add_repl_test(type_inference_paths-bare_cast_of_another_family_refused
	"n ((bv) x:sbf) = y:bv"
	"Incomplete type :bv in \\(bv\\) x:sbf = y:bv[.] The type needs a parameter, as in bv.8.[.]"
	FAIL_REGEX "%[0-9]+:")

# In the body of a function as well: its constants under a cast keep their own
# type, in the definition and with every command after it, which reads the
# session's definitions again.
add_repl_test(type_inference_paths-cast_constant_in_a_function_body
	"h(w:bv[8]) := w + (bv[8]) {3}:bv[4]. sat {1}:sbf = 1. sat h({255}:bv[8]) = {2}:bv[8]. sat h({255}:bv[8]) = {3}:bv[8]"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: T[\r\n][^%]*%[0-9]+: F" REQUIRES bv)
add_repl_test(type_inference_paths-cast_sum_in_a_function_body
	"h(w:bv[8]) := (bv[8]) ((bv[4]) w + {3}:bv[4]). sat {1}:sbf = 1. sat h({30}:bv[8]) = {1}:bv[8]"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: T" REQUIRES bv)
# the type a cast gives is one of the body's, and a function has one type
add_repl_test(type_inference_paths-cast_to_another_type_as_a_function_body_refused
	"h(w:bv[8]) := (bv[4]) w" "Incompatible type information"
	NO_FAIL_REGEX REQUIRES bv)
# The leaves of a cast operand of two widths are refused, as for
# `x:bv[4] & y:bv[2] = z:bv[4]` outside a cast.
add_repl_test(type_inference_paths-cast_operand_of_two_widths_refused
	"n (bv[8]) (x:bv[4] & y:bv[2]) = z:bv[8]"
	"Incompatible type information" FAIL_REGEX "%[0-9]+:")

# Typing a quantifier read the types of its scope by scanning every variable
# the resolver held, those of the scopes already closed included, so a
# formula of n sibling quantifiers cost n^2 steps there. A conjunction of 1000
# of them must answer within the TIMEOUT, which is generous: the scan was the
# part of the cost that grew with the number of earlier quantifiers. A
# control of two keeps its answer.
set(_sibling_quantifiers "(ex v0:sbf v0 = 0)")
foreach(_i RANGE 1 999)
	string(APPEND _sibling_quantifiers " && (ex v${_i}:sbf v${_i} = 0)")
endforeach()
add_repl_test(type_inference_paths-many_sibling_quantifiers_are_quick
	"sat ${_sibling_quantifiers}"
	": T" FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: F" TIMEOUT 60)
add_repl_test(type_inference_paths-control_two_sibling_quantifiers
	"sat (ex v0:sbf v0 = 0) && (ex v1:sbf v1 != 0)"
	": T" FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: F")

# README type inference example 4 also applies to an existential.
# A free variable unified with an untyped binder takes the binder's
# default when its scope closes. An earlier annotation prevents defaulting.
add_repl_test(type_inference_paths-sibling_quantifiers_later_type
	"sat (ex z a = z) && a = 0:sbf"
	"Incompatible type information in 0, expected :tau, found :sbf \\(a has :tau\\)"
	FAIL_REGEX "%[0-9]+:|produced no tree" REQUIRES sbf)
add_repl_test(type_inference_paths-sibling_quantifiers_earlier_type
	"sat ex a (a = 0:sbf && (ex z a = z))" "%1: T"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|Incompatible type|: F" REQUIRES sbf)
add_repl_test(type_inference_paths-sibling_quantifiers_universal
	"sat ex a (a = 0:sbf && (all z a = z))" "%1: F"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|Incompatible type|: T" REQUIRES sbf)
add_repl_test(type_inference_paths-sibling_quantifiers_transitive
	"sat a = b && (ex z a = z) && b = 0:sbf"
	"Incompatible type information in 0, expected :tau, found :sbf \\(b has :tau\\)"
	FAIL_REGEX "%[0-9]+:|produced no tree" REQUIRES sbf)
add_repl_test(type_inference_paths-sibling_quantifiers_outer_scope
	"sat ex a ((ex z a = z) && a = 0:sbf)"
	"Incompatible type information in 0, expected :tau, found :sbf \\(a has :tau\\)"
	FAIL_REGEX "%[0-9]+:|produced no tree" REQUIRES sbf)
add_repl_test(type_inference_paths-sibling_quantifiers_shadowing
	"sat <:a> = 0:sbf && <:b> = 1:bv[1] && (ex z <:a> = z) && (ex z <:b> = z)" "%1: T"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|Incompatible type|: F" REQUIRES sbf bv)
add_repl_test(type_inference_paths-sibling_quantifiers_real_conflict
	"sat (ex z:sbf a = z) && a = 1:bv[1]" "Incompatible type information"
	FAIL_REGEX "%[0-9]+:" REQUIRES sbf bv)
