#
# fex / fall: the variable a functional quantifier binds is typed apart from
# a free variable of the same name and from a variable another quantifier
# binds. Each case gives the answer of the same command with the bound
# variable renamed (`fex y:sbf y`), as renaming a bound variable never
# changes an answer.
#

include(add_repl_test)

# a free x and a bound x of different types
add_repl_test(functional_binder_types-fex_beside_free_variable
	"sat ex x (x:bv[1] = 0 && (fex x:sbf x) != 0)" "%1: T[\r\n]")
add_repl_test(functional_binder_types-fex_beside_free_variable_in_cast
	"sat ex x ((bv[1]) x:bv[1] = 0 && (fex x:sbf x) != 0)" "%1: T[\r\n]")
add_repl_test(functional_binder_types-fall_beside_free_variable
	"sat ex x (x:bv[1] = 0 && (fall x:sbf x) = 0)" "%1: T[\r\n]")
add_repl_test(functional_binder_types-fall_beside_free_variable_normalized
	"n (fall x:bv[8] x) = 0 && x:sbf = 0" "%1: x:sbf = 0[\r\n]")

# the type of the bound x does not reach the free x, which is of type tau:
# tau has elements strictly between 0 and 1
add_repl_test(functional_binder_types-fex_types_no_free_variable_solve
	"solve (fex x:sbf x) != 0 && x = 1" "x := \\{ T \\}:tau")
add_repl_test(functional_binder_types-fex_types_no_free_variable_sat
	"sat ex x ((fex x:bv[1] 0) = 0 && x != 0 && x != 1)" "%1: T[\r\n]")
add_repl_test(functional_binder_types-fex_types_no_free_variable_valid
	"valid all x ((fex x:bv[1] 0) = 0 -> x = 0 || x = 1)" "%1: F[\r\n]")
add_repl_test(functional_binder_types-fall_types_no_free_variable_sat
	"sat ex x ((fall x:bv[1] 0) = 0 && x != 0 && x != 1)" "%1: T[\r\n]")

# a variable of the same name that ex or all binds
add_repl_test(functional_binder_types-fex_inside_ex_of_same_name
	"sat ex x:bv[1] (x = 1 && (fex x:sbf x) != 0)" "%1: T[\r\n]")
add_repl_test(functional_binder_types-fall_inside_all_of_same_name
	"sat all x:bv[1] (x = 1 || (fall x:sbf x) = 0)" "%1: T[\r\n]")

# two functional quantifiers of one name and different types
add_repl_test(functional_binder_types-two_fex_of_one_name
	"sat (fex x:sbf x) != 0 && (fex x:bv[2] x) != 0" "%1: T[\r\n]")

# a member path and a stream are bound as a plain variable is: the free
# x.a (o1) can be 0 while fex of the bound one is 1
add_repl_test(functional_binder_types-fex_member_beside_free_member
	"sat ex x.a (x.a:bv[1] = 0 && (fex x.a:sbf x.a) != 0)" "%1: T[\r\n]")
add_repl_test(functional_binder_types-fex_stream_beside_free_stream
	"sat G (o1[t]:bv[1] = 0 && (fex o1[t]:sbf o1[t]) != 0)" "%1: T[\r\n]")
add_repl_test(functional_binder_types-member_bound_apart
	"(x.a:bv[1] = 0 && (fex x.a:sbf x.a) != 0)"
	"%1: x\\.a:bv\\[1\\] = 0 && fex b1:sbf b1 != 0[\r\n]")
add_repl_test(functional_binder_types-stream_bound_apart
	"o1[t]:bv[1] = 0 && (fex o1[t]:sbf o1[t]) != 0"
	"%1: o1\\[t\\]:bv\\[1\\] = 0 && fex b1:sbf b1 != 0[\r\n]")

# a name the formula already uses (x1) stays the formula's variable
add_repl_test(functional_binder_types-other_name_untouched
	"sat ex x, x1 (x1:sbf = 0 && x:bv[1] = 0 && (fex x:sbf (x & x1)) != 0)" "%1: F[\r\n]")

# the result names a bound variable by its depth, as under ex and all, and the
# messages show the names as written; the free x prints its type, which the
# bound x does not give it
add_repl_test(functional_binder_types-free_name_and_type_kept
	"x:bv[1] = 0 && (fex x:sbf x) != 0"
	"%1: x:bv\\[1\\] = 0 && fex b1:sbf b1 != 0[\r\n]")
add_repl_test(functional_binder_types-message_names_written_variable
	"sat (fex x:sbf x) & x:bv[1] = 0" "Incompatible type information in x"
	NO_TRACE FAIL_REGEX "x[0-9]|%1:")
add_repl_test(functional_binder_types-cast_message_names_written_variable
	"sat (fex x:bv[2] ((bv[4]) x:bv[3])) = 0 && x = 1"
	"Incompatible type information in x"
	NO_TRACE FAIL_REGEX "x[0-9]|%1:")

# controls (the same answer before): one type for both, a type given later
# in the formula, a free x and a bound x in one term
add_repl_test(functional_binder_types-same_type_beside_free_variable
	"sat ex x (x:sbf = 0 && (fex x:sbf x) != 0)" "%1: T[\r\n]")
add_repl_test(functional_binder_types-type_given_later
	"sat ex y ((fex x x) = y && y:sbf = 1)" "%1: T[\r\n]")
add_repl_test(functional_binder_types-free_and_bound_in_one_term
	"sat ex x (x & (fex x:sbf x) = 0)" "%1: T[\r\n]")

add_repl_test(functional_binder_types-member_free_name_kept
	"(x.a:bv[1] = 0 && (fex x.a:sbf x.a) != 0)"
	"%1: x\\.a:bv\\[1\\] = 0 && fex b1:sbf b1 != 0[\r\n]")
add_repl_test(functional_binder_types-stream_free_name_kept
	"o1[t]:bv[1] = 0 && (fex o1[t]:sbf o1[t]) != 0"
	"%1: o1\\[t\\]:bv\\[1\\] = 0 && fex b1:sbf b1 != 0[\r\n]")
# the result names a bound variable b<n>, as for ex and all; the free x
# prints its type, which the bound x does not give it
add_repl_test(functional_binder_types-free_name_kept
	"x:bv[1] = 0 && (fex x:sbf x) != 0"
	"%1: x:bv\\[1\\] = 0 && fex b1:sbf b1 != 0[\r\n]")
