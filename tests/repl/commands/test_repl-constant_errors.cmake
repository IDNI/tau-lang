include(add_repl_test)

#
# Each refusal of a constant of the qlt, qint, nlang and hsb parsers,
# through the typed constant it comes from.
#

# constant_error(<name> <ba> <constant> <message regex>)
function(constant_error name ba constant message)
	add_repl_test(constant_error-${name} "n o1[t]:${ba} = {${constant}}:${ba}"
		"${message}" NO_FAIL_REGEX NO_TRACE FLAGS --color false REQUIRES ${ba})
endfunction()

# A qlt value is one rational: every interval is refused with a hint to
# qint, also one with a bad endpoint, reversed bounds or an empty inside.
constant_error(qlt_interval_not_rational qlt "[1/0,2]"
	"A qlt constant holds one rational. Use qint for sets of \\[a,b\\) intervals, or compare the point with the endpoints.")
constant_error(qlt_singleton_not_rational qlt "3/0"
	"Not a rational or a name as a qlt singleton \\(value=3/0\\)")
constant_error(qlt_interval_reversed qlt "[2,1]"
	"A qlt constant holds one rational")
constant_error(qlt_interval_open_point qlt "(1,1)"
	"A qlt constant holds one rational")
constant_error(qlt_closed_point_interval qlt "[1,1]"
	"A qlt constant holds one rational")
constant_error(qlt_union_of_points qlt "1 | 2"
	"A qlt constant holds one rational")
constant_error(qlt_infinity_singleton qlt "inf"
	"An infinity is not a qlt singleton \\(value=inf\\)")
constant_error(qlt_negative_infinity_singleton qlt "-inf"
	"An infinity is not a qlt singleton \\(value=-inf\\)")
constant_error(qlt_names_its_type qlt "3/0"
	"parsing a constant failed for its type \\(value=3/0 type name=:qlt")

# A constant its own type refuses names that type alone: the types of the
# pack are listed only for a type the pack does not have.
add_repl_test(constant_error-owned_type_lists_no_pack_types
	"n o1[t]:bv[8] = {300}:bv[8]"
	"parsing a constant failed for its type \\(value=300 type name=:bv\\[8\\]\\)"
	FAIL_REGEX "expected=" NO_TRACE FLAGS --color false REQUIRES bv)

constant_error(qint_interval_not_rational qint "[1/0,2)"
	"Not a rational in a qint interval \\(value=1/0\\)")
constant_error(qint_interval_reversed qint "[2,1)"
	"Empty qint interval \\(value=2, 1\\)")
constant_error(qint_interval_empty qint "[1,1)"
	"Empty qint interval \\(value=1, 1\\)")
constant_error(qint_closed_upper_bound qint "[0,1]" "Syntax Error: Unexpected '\\]'")
constant_error(qint_open_lower_bound qint "(1,2)" "Syntax Error: Unexpected '\\('")
constant_error(qint_name qint "x" "Syntax Error: Unexpected 'x'")

constant_error(hsb_index_past_the_dimension hsb "x[5000] < 0"
	"hsb variable is past hsb-max-dimension \\(value=5000 limit=4096\\)")
constant_error(hsb_index_does_not_fit hsb "x[99999999999999999999999] < 0"
	"index of an hsb variable does not fit \\(value=99999999999999999999999\\)")
constant_error(hsb_zero_denominator hsb "x[0] < 1/0"
	"hsb fraction has a zero denominator \\(value=1/0\\)")
constant_error(hsb_no_variable hsb "x[0] < x[0] + 1"
	"hsb half-space needs a variable with a nonzero coefficient")
