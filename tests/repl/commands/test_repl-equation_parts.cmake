#
# One equation that says many independent things: `x | y = 0` is `x = 0 && y = 0`
# in every Boolean algebra, so it costs what the things cost one by one, on every
# road that decides or computes. The names are chosen badly on purpose: with
# every i before every o the diagram of a union of 24 differences has 2^24 nodes.
# TIMEOUT guards the time of an optimized build.
#

include(add_repl_test)

set(_fail "UNKNOWN|rror|limit reached")
foreach(_v differences unlike shared values factors pairs words starts)
	set(_${_v} "")
endforeach()
set(_ins "i1:sbf")
set(_outs "o1:sbf")
foreach(_j RANGE 1 24)
	math(EXPR _k "${_j} + 24")
	list(APPEND _differences "(o${_j}[t] ^ i${_j}[t])")
	list(APPEND _unlike "(o${_j}[t] ^ i${_j}[t])'")
	list(APPEND _shared "(o${_j} ^ (i${_j} & s))")
	list(APPEND _values "(o${_j} ^ i${_j})")
	list(APPEND _factors "(o${_j}[t]:sbf | o${_k}[t]:sbf)")
	list(APPEND _pairs "(o${_j}[t]:sbf ^ o${_k}[t]:sbf)")
	list(APPEND _words "(o${_j}[t]:bv[8] ^ o${_k}[t]:bv[8])")
	list(APPEND _starts "(o${_j}[0]:sbf ^ o${_k}[0]:sbf)")
	if(_j GREATER 1)
		string(APPEND _ins ", i${_j}:sbf")
		string(APPEND _outs ", o${_j}:sbf")
	endif()
endforeach()
foreach(_v differences shared values pairs words starts)
	list(JOIN _${_v} " | " _${_v})
endforeach()
foreach(_v unlike factors)
	list(JOIN _${_v} " & " _${_v})
endforeach()

# ── decisions ────────────────────────────────────────────────────────────────
function(equation_parts_case name question answer)
	add_repl_test(equation_parts-${name} "${question}" ": ${answer}"
		FAIL_REGEX "${_fail}" TIMEOUT 20 ${ARGN})
endfunction()

# The self-check of a T plays the specification, and a run takes such an equation
# whole: these ask for the verdict alone.
set(_verdict_alone ENV TAU_LTL_SELF_CHECK_STEPS=0)
equation_parts_case(union "realizable always (${_differences}) = 0" T ${_verdict_alone})
equation_parts_case(product "realizable always (${_unlike}) = 1" T ${_verdict_alone})
# o1 cannot be both i1 and i2
equation_parts_case(two_values_for_one_output
	"realizable always (${_differences} | (o1[t] ^ i2[t])) = 0" F)
# the dual: some output differs from its input, whatever the inputs are
equation_parts_case(disequation "realizable always (${_differences}) != 0" T ${_verdict_alone})
# parts that share a variable which is given before the outputs are chosen
equation_parts_case(outer_variable
	"valid all s:sbf, ${_ins} ex ${_outs} (${_shared}) = 0" T)
# two members that share their variables are one part, here an equality
equation_parts_case(equality
	"valid all x:sbf ex y:sbf ((y & x') | (y' & x)) = 0" T)

# parts that the writing does not show as a union: x ^ y = x & y is x | y = 0
equation_parts_case(difference_that_is_a_meet
	"valid all x:sbf all y:sbf ((x ^ y = x & y) <-> (x = 0 && y = 0))" T)
equation_parts_case(union_written_as_a_sum
	"valid all x:sbf all y:sbf all z:sbf all w:sbf (((x ^ y) ^ (z ^ w) ^ ((x ^ y) & (z ^ w))) = 0 <-> (x ^ y = 0 && z ^ w = 0))"
	T)

# What two parts share is one thing for both. Taken apart without it, each of
# these has a value for x and one for y.
equation_parts_case(shared_input
	"realizable always ((o1[t]:sbf ^ i1[t]:sbf) | (o2[t]:sbf ^ i1[t]')) = 0" T)
equation_parts_case(shared_input_that_is_chosen
	"sat ex i:sbf, a:sbf, b:sbf ((i & a | a') | (i' & b | b')) = 0" F)
equation_parts_case(shared_constant
	"valid ex x:sbf, y:sbf ((<:c>:sbf & x | x') | (<:c>:sbf' & y | y')) = 0" F)
equation_parts_case(shared_function
	"sat ex f:bf<sbf>[1->1] ex x:sbf, y:sbf ((f(x) | x) | (f(y)' | y)) = 0" F)
equation_parts_case(shared_hidden_stream
	"sat ex o3 always ((o1[t]:sbf ^ o3[t]:sbf) | (o2[t]:sbf ^ o3[t]) | (o1[t] ^ o2[t]')) = 0"
	F)
# over bitvectors too, where 1 is all ones
equation_parts_case(bitvector_law
	"valid all x:bv[4], y:bv[4] ((x & y) = 1 <-> (x = 1 && y = 1))" T)
