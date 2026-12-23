cmake_minimum_required(VERSION 3.22.1 FATAL_ERROR)

# s and i beside the variables that fall and fex bind. A binder keeps the
# name its author wrote unless inference finds a clash inside the input, so a
# replacement that holds that name free was captured by the binder, and a
# pattern that names a binder replaced the binder and what it binds. The
# wrong output is quoted above each case.

include(add_repl_test)

set(_fb_fail "Error|[Aa]ssert|UNKNOWN")

# --- A free variable of the replacement is not captured by a binder.
# fex y (x & y) is x, so replacing x by y gives y. Before: fex y (y & y), 1
add_repl_test(functional_binders-subst_no_capture
	"s (fex y:sbf (x:sbf & y)) [x:sbf / y:sbf]. n %1"
	"%2: y:sbf[\r\n]" FAIL_REGEX "${_fb_fail}|%2: 1")
add_repl_test(functional_binders-inst_no_capture
	"i (fex y:sbf (x:sbf & y)) [x:sbf / y:sbf]. n %1"
	"%2: y:sbf[\r\n]" FAIL_REGEX "${_fb_fail}|%2: 1")
# fall y (x | y) is x. Before: 0
add_repl_test(functional_binders-inst_fall_no_capture
	"i (fall y:sbf (x:sbf | y)) [x:sbf / y:sbf]. n %1"
	"%2: y:sbf[\r\n]" FAIL_REGEX "${_fb_fail}|%2: 0")
# (fex v (y & v)) = 0 is y = 0, satisfiable. Before: F
add_repl_test(functional_binders-subst_no_capture_formula
	"s (fex y:sbf (x:sbf & y)) = 0 [x:sbf / y:sbf]. solve %1"
	"y := [{] 0 [}]:sbf[\r\n]" FAIL_REGEX "${_fb_fail}")
# a history entry. Before: 1
add_repl_test(functional_binders-subst_history_entry
	"fex y:sbf (x:sbf & y). s %1 [x:sbf / y:sbf]. n %2"
	"%3: y:sbf[\r\n]" FAIL_REGEX "${_fb_fail}|%3: 1")
# control: a replacement that holds no bound name is put in as before
add_repl_test(functional_binders-subst_other_name
	"s (fex y:sbf (x:sbf & y)) [x:sbf / z:sbf]. n %1"
	"%2: z:sbf[\r\n]" FAIL_REGEX "${_fb_fail}")

# --- A variable that only a fall or fex binds is not replaced: as under ex
# and all, the pattern names no variable of the input, which stays as it is.
# Before: fex 0 0 = 0
set(_fb_kept "Substitution pattern did not match anything in the input [(]value=y[)]")
add_repl_test(functional_binders-subst_bound_variable_kept
	"s (fex y:sbf (x:sbf & y)) = 0 [y:sbf / 0:sbf]"
	"${_fb_kept}.*%1: fex b1:sbf xb1 = 0[\r\n]" FAIL_REGEX "[Aa]ssert")
add_repl_test(functional_binders-inst_bound_variable_kept
	"i (fall y:sbf (x:sbf | y)) = 0 [y:sbf / 0:sbf]"
	"${_fb_kept}.*%1: fall b1:sbf x[|]b1 = 0[\r\n]" FAIL_REGEX "[Aa]ssert")
# control: the same name written free as well is replaced where it is free.
# The substitution may already print 0; then the normal form is the same
# value, which the history does not store again, so it prints as %1.
add_repl_test(functional_binders-subst_free_and_bound_name
	"s (y:sbf & (fex y:sbf (x:sbf & y))) [y:sbf / 0:sbf]. n %1"
	"%1: [^\r\n]*[\r\n].*%[12]: 0:sbf[\r\n]"
	FAIL_REGEX "${_fb_fail}|refused")
