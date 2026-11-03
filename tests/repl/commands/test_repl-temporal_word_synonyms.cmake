#
# word spellings of the binary temporal operators: until/U, release/R,
# weak_until/W, since/S and trigger/T.
#
# Each pair below must parse to the identical formula: entering a formula
# that already sits in the REPL history reuses its slot, so a repeat prints
# the same %N and the "%1[^%]*%1" regex only matches when both spellings
# landed in slot 1.
#

include(add_repl_test)

add_repl_test(word_synonym-until_equals_U
	"(X = 0) U (Y = 0). (X = 0) until (Y = 0)"
	"%1[^%]*%1")
add_repl_test(word_synonym-release_equals_R
	"(X = 0) R (Y = 0). (X = 0) release (Y = 0)"
	"%1[^%]*%1")
add_repl_test(word_synonym-weak_until_equals_W
	"(X = 0) W (Y = 0). (X = 0) weak_until (Y = 0)"
	"%1[^%]*%1")
add_repl_test(word_synonym-since_equals_S
	"(X = 0) S (Y = 0). (X = 0) since (Y = 0)"
	"%1[^%]*%1")
add_repl_test(word_synonym-trigger_equals_T
	"(X = 0) T (Y = 0). (X = 0) trigger (Y = 0)"
	"%1[^%]*%1")

# an io_var name that begins with a synonym word but keeps going past it
# ("_x" cannot itself start an identifier) must still parse as that one
# whole variable, not the operator plus a dangling remainder.
add_repl_test(word_synonym-identifier_prefix_until
	"until_x := out console. sat G (until_x[t] = 1)" ": T")
add_repl_test(word_synonym-identifier_prefix_release
	"release_x := out console. sat G (release_x[t] = 1)" ": T")
add_repl_test(word_synonym-identifier_prefix_weak_until
	"weak_until_x := out console. sat G (weak_until_x[t] = 1)" ": T")
add_repl_test(word_synonym-identifier_prefix_since
	"since_x := out console. sat G (since_x[t] = 1)" ": T")
add_repl_test(word_synonym-identifier_prefix_trigger
	"trigger_x := out console. sat G (trigger_x[t] = 1)" ": T")

# a word operator after a constant is no name end: "1 weak_until" is not
# the name "weak_" and the operator until
add_repl_test(word_synonym-until_after_constant
	"o1[t] = 1 U o2[t] = 1. o1[t] = 1 until o2[t] = 1"
	"%1[^%]*%1")
add_repl_test(word_synonym-release_after_constant
	"o1[t] = 1 R o2[t] = 1. o1[t] = 1 release o2[t] = 1"
	"%1[^%]*%1")
add_repl_test(word_synonym-weak_until_after_constant
	"o1[t] = 1 W o2[t] = 1. o1[t] = 1 weak_until o2[t] = 1"
	"%1[^%]*%1")
add_repl_test(word_synonym-since_after_constant
	"o1[t] = 1 S o2[t] = 1. o1[t] = 1 since o2[t] = 1"
	"%1[^%]*%1")
add_repl_test(word_synonym-trigger_after_constant
	"o1[t] = 1 T o2[t] = 1. o1[t] = 1 trigger o2[t] = 1"
	"%1[^%]*%1")

# a parenthesis is a boundary, so an operator needs no space beside it
add_repl_test(word_synonym-until_between_parentheses
	"(X = 0)U(Y = 0). (X = 0)until(Y = 0)"
	"%1[^%]*%1")
add_repl_test(word_synonym-weak_until_between_parentheses
	"(X = 0)W(Y = 0). (X = 0)weak_until(Y = 0)"
	"%1[^%]*%1")
add_repl_test(word_synonym-always_before_parenthesis
	"G(X = 0). always(X = 0)"
	"%1[^%]*%1")
add_repl_test(word_synonym-sometimes_before_parenthesis
	"F(X = 0). sometimes(X = 0)"
	"%1[^%]*%1")

# a name that starts or ends with an operator is one whole name
add_repl_test(word_synonym-identifier_prefix_always
	"alwaysx := out console. sat G (alwaysx[t] = 1)" ": T")
add_repl_test(word_synonym-identifier_prefix_sometimes
	"sometimesx := out console. sat G (sometimesx[t] = 1)" ": T")
add_repl_test(word_synonym-identifier_prefix_weak_u
	"weak_u := out console. sat G (weak_u[t] = 1)" ": T")
add_repl_test(word_synonym-identifier_suffix_until
	"x_until := out console. sat G (x_until[t] = 1)" ": T")
add_repl_test(word_synonym-identifier_prefix_releaser
	"releaser := out console. sat G (releaser[t] = 1)" ": T")
# A one-letter prefix operator before a letter is the operator where the rest
# is a formula, so a name that starts with one stands in parentheses there.
add_repl_test(word_synonym-identifier_prefix_G
	"Gx := out console. sat G ((Gx[t]) = 1)" ": T")
add_repl_test(word_synonym-identifier_prefix_F
	"Fx := out console. sat G ((Fx[t]) = 1)" ": T")
add_repl_test(word_synonym-identifier_prefix_U
	"untilx := out console. sat G (untilx[t] = 1)" ": T")
add_repl_test(word_synonym-identifier_prefix_A
	"Ax := out console. sat G ((Ax[t]) = 1)" ": T")
add_repl_test(word_synonym-identifier_prefix_E
	"Ex := out console. sat G ((Ex[t]) = 1)" ": T")
add_repl_test(word_synonym-A_before_parenthesis
	"sat A(o1[t] = 1)" "require the ctl_star" NO_FAIL_REGEX)
add_repl_test(word_synonym-E_before_parenthesis
	"sat E(o1[t] = 1)" "require the ctl_star" NO_FAIL_REGEX)

# an operator word that runs into a name is no operator
add_repl_test(word_synonym-until_into_name
	"o1[t] = 1 untilx = 0"
	"Syntax Error" NO_FAIL_REGEX)
