#
# order normal form (dnf) tests
#

#
# wff
#

add_repl_test(normal_forms-dnf_wff_T "dnf T" ": T")
add_repl_test(normal_forms-dnf_wff_F "dnf F" ": F")
add_repl_test(normal_forms-dnf_wff_dist_right "dnf (X=0 && (Y=0 || Z=0))" ": X = 0 && Y = 0 \\|\\| X = 0 && Z = 0")
add_repl_test(normal_forms-dnf_wff_dist_left "dnf ((X=0 || Y=0) && Z=0)" ": X = 0 && Z = 0 \\|\\| Z = 0 && Y = 0")
add_repl_test(normal_forms-dnf_wff_mem_abs "T. dnf %1" "%1[^:]*: T.*%[0-9]+[^:]*: T")
add_repl_test(normal_forms-dnf_wff_mem_rel "T. dnf %-0" "%1[^:]*: T.*%[0-9]+[^:]*: T")

#
# bf
#

add_repl_test(normal_forms-dnf_bf_1 "dnf 1" ": 1")
add_repl_test(normal_forms-dnf_bf_0 "dnf 0" ": 0")
add_repl_test(normal_forms-dnf_bf_dist_right "dnf (X & (Y | Z))" ": ..\\|..")
add_repl_test(normal_forms-dnf_bf_dist_left "dnf ((X | Y) & Z)" ": ..\\|..")
add_repl_test(normal_forms-dnf_bf_mem_abs "1. dnf %1" "%1[^:]*: 1.*%[0-9]+[^:]*: 1")
add_repl_test(normal_forms-dnf_bf_mem_rel "1. dnf %-0" "%1[^:]*: 1.*%[0-9]+[^:]*: 1")

#
# xor (issue #129: `dnf (x ^ (x & y))` answered `x` and logged an error)
#

add_repl_test(normal_forms-dnf_bf_xor_nested "dnf (x ^ (x & y))" ": xy'")
add_repl_test(normal_forms-dnf_bf_xnor_conj "dnf ((x ^ y)' & z)" ": x'y'z\\|xyz")

# The splitter of a run does not come from the names the session met first:
# the output of the same run is the same after {a}, after {a} then {b},
# after {b} then {a}, and with no earlier question.
foreach(_primer "T" "{a}:sbf" "sat { a }:sbf != 0:sbf. sat { b }:sbf != 0:sbf"
		"sat { b }:sbf != 0:sbf. sat { a }:sbf != 0:sbf")
	string(MAKE_C_IDENTIFIER "p${_primer}" _id)
	add_multiline_repl_test(dnf_cmd-sbf_splitter_by_name-${_id}
		"o\\[0\\] := x1'"
		"${_primer}" "o:sbf := out console"
		"run 1 steps G (o[t] != 0 && o[t] != 1)"
		FAIL_REGEX "o\\[0\\] := [ab]" REQUIRES sbf)
endforeach()
