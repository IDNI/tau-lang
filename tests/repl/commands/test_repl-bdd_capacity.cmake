# A grouped variable order makes the BDD for a disjunction of pairs large.
# Interleaving the same variables makes it small. Either order must give
# the same decisions, including when the grouped order came from a prior line.
set(_bdd_pairs)
set(_bdd_a)
set(_bdd_b)
foreach(i RANGE 1 18)
	list(APPEND _bdd_pairs "(a${i}&b${i})")
	list(APPEND _bdd_a "a${i}")
	list(APPEND _bdd_b "b${i}")
endforeach()
list(JOIN _bdd_pairs "|" _bdd_sum)
set(_bdd_names ${_bdd_a} ${_bdd_b})
list(JOIN _bdd_names "|" _bdd_order)
set(_bdd_query "sat ex x x:sbf = {${_bdd_sum}}:sbf")

add_repl_test(bdd_capacity-fresh "${_bdd_query}" ": T" NO_TRACE)
add_multiline_repl_test(bdd_capacity-grouped_order
	"%1: T[\r\n].*%1: T[\r\n].*%2: F[\r\n]"
	"sat ex y y:sbf = {${_bdd_order}}:sbf" "${_bdd_query}"
	"sat {${_bdd_sum}}:sbf = 0"
	FLAGS --benchmarks=false -S error)

# Two smaller constants whose intersection is nonzero and requires a large
# table. A variable encountered after that intersection must still be exact.
set(_bdd_low_pairs)
set(_bdd_high_pairs)
foreach(i RANGE 0 16)
	if(i LESS 9)
		list(APPEND _bdd_low_pairs "(x${i}^y${i})'")
	else()
		list(APPEND _bdd_high_pairs "(x${i}^y${i})'")
	endif()
endforeach()
list(JOIN _bdd_low_pairs "&" _bdd_low_pairs)
list(JOIN _bdd_high_pairs "&" _bdd_high)
set(_bdd_order)
foreach(v x y)
	foreach(i RANGE 0 16)
		list(APPEND _bdd_order "${v}${i}")
	endforeach()
endforeach()
list(JOIN _bdd_order "|" _bdd_order)
set(_bdd_prime "sat {${_bdd_order}}:sbf != 0")
set(_bdd_low "{${_bdd_low_pairs}}:sbf")
set(_bdd_both "${_bdd_low} & {${_bdd_high}}:sbf")

# Exercise parsing, the API, the LTL verdict printer and the step that
# first combines the input with the specification. Keep the output of the
# step one bit even when the constant itself has a large printed form.
add_multiline_repl_test(bdd_capacity-fresh_variable
	"%1: T[\r\n].*%1: T[\r\n]"
	"${_bdd_prime}" "sat {(${_bdd_low_pairs}&${_bdd_high})&z}:sbf != 0")
add_multiline_repl_test(bdd_capacity-whatis
	"node type: wff[\r\n]"
	"${_bdd_prime}" "whatis (${_bdd_both}) != 0")
# whatis shows the formula as written; normalize takes the product
add_multiline_repl_test(bdd_capacity-normalize
	"%1: T[\r\n].*%1: T[\r\n]"
	"${_bdd_prime}" "normalize (${_bdd_both}) != 0")
add_multiline_repl_test(bdd_capacity-ltl
	"[\r\n]REALIZABLE[\r\n].*[\r\n]UNREALIZABLE[\r\n]"
	"${_bdd_prime}" "ltl G (${_bdd_both} != 0)" "ltl G (${_bdd_both} = 0)"
	REQUIRES ltlsynt)
add_multiline_repl_test(bdd_capacity-run_steps
	"o1\\[0\\] := 1[\r\n].*o1\\[1\\] := 0[\r\n]"
	"${_bdd_prime}" "i1:sbf := in console. o1:sbf := out console. run 2 steps G ((i1[t] & ${_bdd_low} != 0 -> o1[t] = 1) && (i1[t] & ${_bdd_low} = 0 -> o1[t] = 0))"
	"${_bdd_high}" "0" FLAGS --benchmarks=false)

# Interleave a repeated large question with the later commands that consult
# the node and handle tables and the parser's constant cache.
add_multiline_repl_test(bdd_capacity-session_continues
	"%1: T[\r\n].*%1: T[\r\n].*%1: T[\r\n].*%1: T[\r\n].*%2: F[\r\n].*: T[\r\n].*x := \\{ p q \\| s' \\}:sbf.*: T[\r\n].*: F[\r\n]"
	"${_bdd_prime}" "sat ${_bdd_both} != 0" "sat ${_bdd_both} != 0"
	"sat {(r1 & r4') | (r2 & r7 & r3') | (r3 ^ r8) | (r5 & r6 & r1')}:sbf != 0"
	"sat {(a & b) | (a' & c)}:sbf & {b' & c'}:sbf != 0"
	"valid {(a & b) | (a' & c) | (b & c)}:sbf = {(a & b) | (a' & c)}:sbf"
	"solve x:sbf = {(p & q) | s'}:sbf"
	"normalize {(a & b) | (a & b')}:sbf != 0"
	"sat {d ^ e ^ f ^ g ^ h}:sbf & {d ^ e ^ f ^ g ^ h}:sbf' != 0")
