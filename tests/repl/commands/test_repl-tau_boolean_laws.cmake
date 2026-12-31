# The laws of a Boolean algebra between values of type tau, asked of `sat` as
# equations of closed values: `{ S }:tau` is the set of programs that realize
# S, `|` is the union, `&` the intersection and `'` the complement, so each
# law holds whatever the specifications are.
#
# An intersection of two or more complements is decided over inputs that Tau
# adds: the program predicts, for each complement, a path of the inputs that
# breaks it, and an added input tells the paths apart. Those inputs were taken
# for outputs of the program, which then chose the value it had to predict,
# so every such intersection had a program, and the laws that need one to be
# empty failed: `A | (A & B) = A` answered F, for any A and B.
#
# Every law is asked of four triples of specifications: outputs kept at 0
# and a copier; a value of an atomless type with an eventuality; the first step
# alone; and a reference to the step before. In the second half the meet of a
# and b is written inside the braces, `{ a && b }:tau`, where no law of the
# expression as written gives the answer: only the sets of programs do.
#
# Each law is asked a second time by the runs of the specifications
# (`program-set-route runs`), which adds no stream.

include(add_repl_test)

set(_tbl_fail "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|contradicts itself|ssert|Segmentation|Aborted|time limit")

# tau_law(<name> <equation> T|F): `sat <equation>` answers %1: <verdict>
function(tau_law name equation verdict)
	if(verdict STREQUAL "T")
		set(_other "F")
	else()
		set(_other "T")
	endif()
	add_repl_test(tau_boolean_laws-${name} "sat ${equation}"
		"%1: ${verdict}[\r\n]"
		FAIL_REGEX "${_tbl_fail}|%1: ${_other}" REQUIRES ltlsynt)
	add_repl_test(tau_boolean_laws-by_runs-${name} "sat ${equation}"
		"%1: ${verdict}[\r\n]" FLAGS --program-set-route runs
		FAIL_REGEX "${_tbl_fail}|%1: ${_other}" REQUIRES ltlsynt)
endfunction()

# tau_laws(<triple> <a> <b> <c> <verdict of A & B = 0>): no two of the three
# values are equal, none is 0 or 1, and some program is in neither A nor B
function(tau_laws triple a b c disjoint)
	set(A "{ ${a} }:tau")
	set(B "{ ${b} }:tau")
	set(C "{ ${c} }:tau")
	set(AB "{ (${a}) && (${b}) }:tau")
	tau_law(${triple}-nothing_is_in_a_value_and_its_complement
		"${A} & ${A}' = 0" T)
	tau_law(${triple}-nothing_is_in_a_value_and_two_complements
		"${A} & ${A}' & ${B}' = 0" T)
	tau_law(${triple}-nothing_is_in_two_values_and_their_complements
		"${A} & ${B} & ${A}' & ${B}' = 0" T)
	tau_law(${triple}-everything_is_in_a_value_or_its_complement
		"${A} | ${A}' = 1" T)
	tau_law(${triple}-double_complement "${A}'' = ${A}" T)
	tau_law(${triple}-de_morgan_of_a_join "(${A} | ${B})' = ${A}' & ${B}'" T)
	tau_law(${triple}-de_morgan_of_a_meet "(${A} & ${B})' = ${A}' | ${B}'" T)
	tau_law(${triple}-absorption_of_a_meet "${A} | (${A} & ${B}) = ${A}" T)
	tau_law(${triple}-absorption_of_a_join "${A} & (${A} | ${B}) = ${A}" T)
	tau_law(${triple}-a_meet_distributes_over_a_join
		"${A} & (${B} | ${C}) = (${A} & ${B}) | (${A} & ${C})" T)
	tau_law(${triple}-a_join_distributes_over_a_meet
		"${A} | (${B} & ${C}) = (${A} | ${B}) & (${A} | ${C})" T)

	# the meet written inside the braces
	tau_law(${triple}-inner_meet_is_the_meet "${AB} = ${A} & ${B}" T)
	tau_law(${triple}-inner_meet_is_absorbed "${A} | ${AB} = ${A}" T)
	tau_law(${triple}-inner_meet_is_below_both
		"${AB} & (${A}' | ${B}') = 0" T)
	tau_law(${triple}-inner_meet_and_two_complements
		"${AB} & ${A}' & ${B}' = 0" T)
	tau_law(${triple}-value_outside_both_an_inner_meet_and_the_other
		"${A} & ${AB}' & ${B} = 0" T)
	tau_law(${triple}-de_morgan_of_an_inner_meet "${AB}' = ${A}' | ${B}'" T)
	tau_law(${triple}-value_less_an_inner_meet "${A} & ${AB}' = ${A} & ${B}'" T)

	# what is no law stays false
	tau_law(${triple}-two_values_are_not_equal "${A} = ${B}" F)
	tau_law(${triple}-a_join_with_another_value_is_larger
		"${A} | ${B} = ${A}" F)
	tau_law(${triple}-some_program_is_in_neither "${A}' & ${B}' = 0" F)
	tau_law(${triple}-some_program_is_in_neither_nor_in_their_meet
		"${A}' & ${B}' & ${AB}' = 0" F)
	tau_law(${triple}-meet_of_the_values "${A} & ${B} = 0" ${disjoint})
endfunction()

tau_laws(outputs
	"always o1[t]:bv[1] = 0"
	"always o2[t]:bv[1] = 0"
	"always o1[t]:bv[1] = i1[t]:bv[1]" F)
# the copier of an sbf input, and an output that is nonzero at some step
tau_laws(atomless
	"always o1[t]:sbf = i1[t]:sbf"
	"sometimes o2[t]:sbf != 0"
	"always (o1[t]:sbf = 0 || o2[t]:sbf = 0)" F)
# at step 0 no program writes 0 for every input and copies the input as well
tau_laws(first_step
	"o1[0]:bv[1] = 0"
	"o1[0]:bv[1] = i1[0]:bv[1]"
	"o2[0]:bv[1] = 1" T)
tau_laws(step_before
	"always o1[t]:bv[1] = o1[t-1]:bv[1]"
	"always o2[t]:bv[1] = i1[t-1]:bv[1]"
	"always o1[t]:bv[1] = 1" F)

# the option takes its three words, and `both` compares the two ways
add_repl_test(tau_boolean_laws-route_option
	"set program-set-route runs. get program-set-route. set program-set-route both. get program-set-route. set program-set-route streams. get program-set-route"
	"program-set-route: *runs.*program-set-route: *both.*program-set-route: *streams"
	FAIL_REGEX "${_tbl_fail}")
add_repl_test(tau_boolean_laws-route_option_refuses_another_word
	"set program-set-route sideways"
	"does not take the value \\(name=program-set-route value=sideways( expected=[^)]*)?\\)"
	NO_FAIL_REGEX)
add_repl_test(tau_boolean_laws-both_ways_of_a_copier_outside_a_constant
	"set program-set-route both. sat { always o1[t]:sbf = i1[t]:sbf }:tau & { always o1[t]:sbf = 0 }:tau' != 0"
	"%1: T[\r\n]" FAIL_REGEX "${_tbl_fail}|%1: F" REQUIRES ltlsynt)

# The mask admits c = 0 and the output difference admits c = 1.
# Neither choice constrains the c beside the value.
foreach(_route streams runs)
	set(_flags FLAGS --program-set-route ${_route})
	add_repl_test(tau_boolean_laws-constant_bounds_an_input-${_route}
		"sat { always (i1[t]:sbf & <:c>:sbf) = 0 }:tau != 0 && <:c>:sbf != 0"
		"%1: T[\r\n]" ${_flags} FAIL_REGEX "${_tbl_fail}|%1: F"
		REQUIRES ltlsynt)
	add_repl_test(tau_boolean_laws-constant_zero_frees_the_input-${_route}
		"sat { always (i1[t]:sbf & <:c>:sbf) = 0 }:tau != 0 && <:c>:sbf = 0"
		"%1: T[\r\n]" ${_flags} FAIL_REGEX "${_tbl_fail}|%1: F"
		REQUIRES ltlsynt)
	add_repl_test(tau_boolean_laws-constant_output_outside_zero-${_route}
		"sat { always o1[t]:sbf = <:c>:sbf }:tau & { always o1[t]:sbf = 0 }:tau' != 0 && <:c>:sbf = 0"
		"%1: T[\r\n]" ${_flags} FAIL_REGEX "${_tbl_fail}|%1: F"
		REQUIRES ltlsynt)
	add_repl_test(tau_boolean_laws-constant_output_outside_zero_else-${_route}
		"valid { always o1[t]:sbf = <:c>:sbf }:tau & { always o1[t]:sbf = 0 }:tau' != 0 || <:c>:sbf = 0"
		"%1: T[\r\n]" ${_flags} FAIL_REGEX "${_tbl_fail}|%1: F"
		REQUIRES ltlsynt)
	add_repl_test(tau_boolean_laws-union_over_the_values_of_a_constant-${_route}
		"valid ({ always (i1[t]:bv[1] & <:c>:bv[1]) = 0 }:tau | { always (i1[t]:bv[1] & <:c>:bv[1]') = 0 }:tau) != 0"
		"%1: T[\r\n]" ${_flags} FAIL_REGEX "${_tbl_fail}|%1: F"
		REQUIRES ltlsynt)
	# The union is nonempty even though some c belong to neither side.
	add_repl_test(tau_boolean_laws-union_and_a_constant_between-${_route}
		"valid ({ always (i1[t]:sbf & <:c>:sbf) = 0 }:tau | { always (i1[t]:sbf & <:c>:sbf') = 0 }:tau) != 0"
		"%1: T[\r\n]" ${_flags} FAIL_REGEX "${_tbl_fail}|%1: F"
		REQUIRES ltlsynt)
endforeach()

# A value asks the same whatever stands beside it, and it and its complement
# leave no program out: X realizes some program, so one of X & C and X & C' does,
# and both do where the past before the values decides C.
# tau_split(<name> <X> <C> <verdict of X & C> <verdict of X & C'>)
function(tau_split name x c verdict outside)
	add_repl_test(tau_boolean_laws-by_runs-split-${name}
		"realizable { ${x} }:tau & { ${c} }:tau != 0"
		"%1: ${verdict}[\r\n]" FLAGS --program-set-route runs
		FAIL_REGEX "${_tbl_fail}" REQUIRES ltlsynt)
	add_repl_test(tau_boolean_laws-by_runs-split-${name}_complement
		"realizable { ${x} }:tau & { ${c} }:tau' != 0"
		"%1: ${outside}[\r\n]" FLAGS --program-set-route runs
		FAIL_REGEX "${_tbl_fail}" REQUIRES ltlsynt)
endfunction()
# `o1 = 0 until o2 = 1` is false at step 0 in the first and true in the second,
# although o3 looks back one step. At a step before the values it can be true for
# the first, with o2 = 1 there, and false for the second, with o1 = 1 and o2 = 0.
tau_split(eventuality_once_beside_a_look_back
	"(always o3[t]:bv[1] = i1[t-1]:bv[1]) && o2[0]:bv[1] = 0 && o1[0]:bv[1] = 1 && o2[1]:bv[1] = 1"
	"T since ((o1[t]:bv[1] = 0) until (o2[t]:bv[1] = 1))" T T)
tau_split(eventuality_always_beside_a_look_back
	"(always o3[t]:bv[1] = i1[t-1]:bv[1]) && o2[0]:bv[1] = 1 && o1[1]:bv[1] = 1 && o2[1]:bv[1] = 0"
	"F trigger ((o1[t]:bv[1] = 0) until (o2[t]:bv[1] = 1))" T T)
tau_repl_open(tau_boolean_laws-by_runs-split-eventuality_once_beside_a_look_back)
tau_repl_open(tau_boolean_laws-by_runs-split-eventuality_always_beside_a_look_back_complement)
# broken at step 0 alone, beside a statement that looks back from step 1 on
tau_split(broken_first_beside_a_since
	"o2[0]:bv[1] = 1 && (always (([t = 0]) || o2[t]:bv[1] = 0)) && (always o1[t]:bv[1] = 0)"
	"(always o2[t]:bv[1] = 0) && ((o1[t]:bv[1] = 0) since (o1[t-1]:bv[1] = 0))" F T)
tau_split(broken_first_beside_an_until
	"o3[0]:bv[1] = 1 && (always (([t = 0]) || o3[t]:bv[1] = 0)) && (always o1[t]:bv[1] = 0) && (always o4[t]:bv[1] = 0) && (always o5[t]:bv[1] = 1)"
	"((always o1[t-1]:bv[1] = 0) || (always o2[t-1]:bv[1] = 0)) && (always o3[t]:bv[1] = 0) && ((o4[t-1]:bv[1] = 0) until (o5[t]:bv[1] = 1))" F T)
# whatever o2 was, o1 is 0 from step 1 on: the first is below the second
tau_split(a_look_back_that_makes_no_difference
	"always o1[t]:bv[1] = 0"
	"always ([t = 0] || (o1[t]:bv[1] = 0 && o2[t-1]:bv[1] = 0) || (o1[t]:bv[1] = 0 && o2[t-1]:bv[1] != 0))" T F)
