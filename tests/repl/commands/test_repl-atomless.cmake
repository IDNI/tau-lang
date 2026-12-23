# Atomless Boolean algebras are not the 2-element one. tau, sbf, qint and hsb
# are atomless (their descriptors say so): an element is not just 0 or 1, and
# below every nonzero element there is a smaller nonzero one. Every check
# below gets another answer in the 2-element algebra, so code that reasons
# about values of these types as if they were only 0 or 1, or that replaces
# a value by another one because a test called them equal, fails here. The
# finite bv[n] is the control: there the same sentences get the answers of a
# finite algebra. (nlang is atomless too, but its answers come from an
# external oracle; it is left out.)
#
# tau is ONE Boolean algebra, under its semantic operations: a value `{ S }:tau` is the set of programs realizing S, its zero
# is unrealizability, and between tau values `&` is the intersection
# (`&&&`), `|` the union (`|||`) and `'` the complement (`-`). With the
# formula operations (&&, ||, !) and that zero it would be none:
# {always i1 = 0} and {sometimes i1 != 0} are each 0, and their formula
# disjunction is 1, while their union `|` is 0. The four checks that write
# &, | or ' between values (order_written_out, every_element_splits,
# decreasing_below_the_inputs, meet_of_the_inputs_and_a_value_below) left
# tau out until that meaning was fixed; they include it again, with the
# answers of an atomless algebra.

set(TAU_ATOMLESS_CHECKER "${CMAKE_SOURCE_DIR}/tests/repl/check_atomless_run.sh")

# tau_atomless_case(<name> <command> T|F [args]): the command answers %1:
# <verdict>; what follows goes to add_repl_test.
function(tau_atomless_case name cmd verdict)
	if(verdict STREQUAL "T")
		set(_other "F")
	else()
		set(_other "T")
	endif()
	add_repl_test(atomless-${name} "${cmd}" "%1: ${verdict}[\r\n]"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: ${_other}|time limit"
		NO_TRACE ${ARGN})
endfunction()

# --- the defining property -----------------------------------------------
# for all x, x != 0 -> exists y, 0 < y < x
foreach(_t sbf tau qint hsb)
	tau_atomless_case(${_t}_has_no_atoms
		"normalize all x:${_t} (x != 0 -> ex y:${_t} (0 < y && y < x))" T)
endforeach()
# the same with the order written out (y <= x is y & x' = 0)
foreach(_t sbf tau)
	tau_atomless_case(${_t}_has_no_atoms_order_written_out
		"normalize all x:${_t} (x != 0 -> ex y:${_t} (y != 0 && (y & x') = 0 && y != x))" T)
endforeach()
# A finite algebra has atoms: the sentence is false there.
tau_atomless_case(bv1_has_atoms
	"normalize all x:bv[1] (x != 0 -> ex y:bv[1] (0 < y && y < x))" F)
tau_atomless_case(bv8_has_atoms
	"normalize all x:bv[8] (x != 0 -> ex y:bv[8] (y != 0 && (y & x') = 0 && y != x))" F)

# --- sentences the 2-element algebra answers the other way -----------------
foreach(_t sbf tau qint hsb)
	# an element that is neither 0 nor 1
	tau_atomless_case(${_t}_has_an_element_other_than_0_and_1
		"normalize ex x:${_t} (x != 0 && x != 1)" T)
	# x != 0 does not make x = 1
	tau_atomless_case(${_t}_nonzero_is_not_one
		"normalize all x:${_t} (x != 0 -> x = 1)" F)
endforeach()
# the control: in the 2-element algebra the answers are the other way round
tau_atomless_case(bv1_is_the_two_element_algebra
	"normalize all x:bv[1] (x != 0 -> x = 1) && !(ex x:bv[1] (x != 0 && x != 1))" T)
# every nonzero element is the join of two disjoint nonzero parts (for tau:
# a program set splits by a fresh output the value does not read)
foreach(_t sbf qint tau)
	tau_atomless_case(${_t}_every_element_splits
		"normalize all x:${_t} (x != 0 -> ex y:${_t} ex z:${_t} (y != 0 && z != 0 && (y & z) = 0 && (y | z) = x))" T)
endforeach()
# below a nonzero constant there is a smaller nonzero element
tau_atomless_case(sbf_below_a_constant
	"normalize ex y:sbf (0 < y && y < {a}:sbf)" T)
tau_atomless_case(qint_below_a_constant
	"normalize ex y:qint (0 < y && y < { [0, 1) }:qint)" T)
# a specification is an element strictly between 0 and 1
tau_atomless_case(tau_specification_strictly_between_0_and_1
	"normalize { G o1[t]:sbf = 0 }:tau != 0 && { G o1[t]:sbf = 0 }:tau != 1" T)

# --- realizability --------------------------------------------------------
# An output strictly between 0 and any nonzero input: realizable only when
# the input is never an atom.
foreach(_t sbf qint tau)
	tau_atomless_case(${_t}_strictly_below_the_input_realizable
		"realizable G (i1[t]:${_t} != 0 -> (o1[t]:${_t} != 0 && o1[t]:${_t} < i1[t]:${_t}))" T)
endforeach()
tau_atomless_case(bv8_strictly_below_the_input_unrealizable
	"realizable G (i1[t]:bv[8] != 0 -> (o1[t]:bv[8] != 0 && (o1[t]:bv[8] & i1[t]:bv[8]') = 0 && o1[t]:bv[8] != i1[t]:bv[8]))" F)
# A sequence that decreases forever and never reaches 0.
foreach(_t sbf qint tau)
	tau_atomless_case(${_t}_decreasing_forever_realizable
		"realizable G (o1[t]:${_t} != 0 && ([t > 0] -> o1[t]:${_t} < o1[t-1]:${_t}))" T)
endforeach()
# In a finite algebra every such sequence ends. (bv[8] is left out: it is
# slow to decide, a known performance bug.)
foreach(_w 1 3)
	tau_atomless_case(bv${_w}_decreasing_forever_unrealizable
		"realizable G (o1[t]:bv[${_w}] != 0 && ([t > 0] -> o1[t]:bv[${_w}] < o1[t-1]:bv[${_w}]))" F)
endforeach()
# Decreasing, and below the input whenever the input overlaps the last
# output: the output depends on the inputs.
foreach(_t sbf qint tau bv[2])
	if(_t STREQUAL "bv[2]")
		set(_v F)
		set(_n bv2)
	else()
		set(_v T)
		set(_n ${_t})
	endif()
	# a value of type tau is kept as written and grows with every step it is
	# split, so the check of the verdict on a run takes 6 steps, not 64
	set(_check)
	if(_t STREQUAL "tau")
		set(_check ENV TAU_LTL_SELF_CHECK_STEPS=6)
	endif()
	tau_atomless_case(${_n}_decreasing_below_the_inputs
		"realizable G (o1[t]:${_t} != 0 && ([t > 0] -> (o1[t]:${_t} < o1[t-1]:${_t} && ((o1[t-1]:${_t} & i1[t]:${_t}) = 0 || o1[t]:${_t} < (o1[t-1]:${_t} & i1[t]:${_t}))))) && (i1[0]:${_t} = 0 || o1[0]:${_t} < i1[0]:${_t})"
		${_v} ${_check})
endforeach()
# o1 is the meet of the inputs while it stays nonzero, starting at 1, and
# o2 lies strictly between 0 and o1. The inputs can drive the meet down to
# an atom of a finite algebra, where nothing lies strictly below it.
foreach(_t sbf qint tau bv[2] bv[8])
	if(_t MATCHES "^bv")
		set(_v F)
	else()
		set(_v T)
	endif()
	string(REPLACE "[" "" _n "${_t}")
	string(REPLACE "]" "" _n "${_n}")
	tau_atomless_case(${_n}_meet_of_the_inputs_and_a_value_below
		"realizable G ([t > 0] -> (o1[t-1]:${_t} & i1[t]:${_t} != 0 -> o1[t]:${_t} = o1[t-1]:${_t} & i1[t]:${_t} && 0 < o2[t]:${_t} && o2[t]:${_t} < o1[t]:${_t})) && o1[0]:${_t} = 1"
		${_v})
endforeach()

# --- runs, each step checked with tau itself -------------------------------
# check_atomless_run.sh reads every value the run printed back as a constant
# and asks tau whether the step holds, so a value forced to 0 or 1, or a
# value replaced by another, fails the check.
function(tau_atomless_run name type property steps payload)
	add_raw_repl_test(atomless-run_${name}
		"printf '${payload}q\\nq\\nq\\n' | ${TAU_RUN} -X | bash ${TAU_ATOMLESS_CHECKER} \"${TAU_RUN}\" ${type} ${property} ${steps}"
		"atomless run checked at ${steps} steps"
		FAIL_REGEX "ATOMLESS CHECK FAILED|Error|unsat|time limit")
endfunction()
# decreasing forever, no input
tau_atomless_run(sbf_decreasing sbf decreasing 8
	"run 8 steps G (o1[t]:sbf != 0 && ([t > 0] -> o1[t]:sbf < o1[t-1]:sbf)).\\n")
tau_atomless_run(qint_decreasing qint decreasing 6
	"run 6 steps G (o1[t]:qint != 0 && ([t > 0] -> o1[t]:qint < o1[t-1]:qint)).\\n")
tau_atomless_run(tau_decreasing tau decreasing 3
	"run 3 steps G (o1[t]:tau != 0 && ([t > 0] -> o1[t]:tau < o1[t-1]:tau)).\\n")
# The value of a step is computed from the one before it, so the expressions
# grow; written with each constant once they stay decidable step after step.
tau_atomless_run(tau_decreasing_six_steps tau decreasing 6
	"run 6 steps G (o1[t]:tau != 0 && ([t > 0] -> o1[t]:tau < o1[t-1]:tau)).\\n")
# decreasing and below the inputs it overlaps; y\x27 is disjoint from the
# output of step 1, which is below y
tau_atomless_run(sbf_decreasing_below_the_inputs sbf below_input 6
	"run 6 steps G (o1[t]:sbf != 0 && ([t > 0] -> (o1[t]:sbf < o1[t-1]:sbf && ((o1[t-1]:sbf & i1[t]:sbf) = 0 || o1[t]:sbf < (o1[t-1]:sbf & i1[t]:sbf))))) && (i1[0]:sbf = 0 || o1[0]:sbf < i1[0]:sbf).\\nx\\ny\\ny\\x27\\n1\\nx & z\\nz\\x27\\n")
tau_atomless_run(qint_decreasing_below_the_inputs qint below_input 5
	"run 5 steps G (o1[t]:qint != 0 && ([t > 0] -> (o1[t]:qint < o1[t-1]:qint && ((o1[t-1]:qint & i1[t]:qint) = 0 || o1[t]:qint < (o1[t-1]:qint & i1[t]:qint))))) && (i1[0]:qint = 0 || o1[0]:qint < i1[0]:qint).\\n[0, 1)\\n[1/2, 2)\\n[5, 6)\\ntop\\n[0, 1/1000)\\n")
# the meet of the inputs and a value strictly below it (step 0 reads no
# input; the inputs overlap the meet, so it shrinks at every step)
tau_atomless_run(sbf_meet_of_the_inputs sbf meet 6
	"run 6 steps G ([t > 0] -> (o1[t-1]:sbf & i1[t]:sbf != 0 -> o1[t]:sbf = o1[t-1]:sbf & i1[t]:sbf && 0 < o2[t]:sbf && o2[t]:sbf < o1[t]:sbf)) && o1[0]:sbf = 1.\\nx\\nx & y\\ny\\nx & y & z\\n1\\n")
tau_atomless_run(qint_meet_of_the_inputs qint meet 6
	"run 6 steps G ([t > 0] -> (o1[t-1]:qint & i1[t]:qint != 0 -> o1[t]:qint = o1[t-1]:qint & i1[t]:qint && 0 < o2[t]:qint && o2[t]:qint < o1[t]:qint)) && o1[0]:qint = 1.\\n[0, 10)\\n[2, 20)\\n[3, 4)\\ntop\\n[3, 7/2)\\n")
# A value strictly below a set of programs: an expression such as A & A' keeps
# its form where it is empty, and the solver took it for a nonzero part of A,
# so that it gave A itself.
foreach(_case
		"a_set|{ always o3[t]:bv[1] = 0 }:tau"
		"a_complement|{ always o3[t]:bv[1] = 0 }:tau'"
		"a_union|({ always o3[t]:bv[1] = 0 }:tau | { always o4[t]:bv[1] = i1[t]:bv[1] }:tau)")
	string(REGEX MATCH "^([a-z_]+)[|](.*)$" _case "${_case}")
	set(_name ${CMAKE_MATCH_1})
	set(_set "${CMAKE_MATCH_2}")
	add_repl_test(atomless-tau_strictly_below_${_name}
		"solve x:tau != 0 && x < ${_set}" "x := "
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|not satisfy|no solution|UNKNOWN"
		REQUIRES ltlsynt bv)
endforeach()
