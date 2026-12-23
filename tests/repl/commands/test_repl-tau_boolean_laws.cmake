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
