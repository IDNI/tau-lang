#
# What somebody meets who writes a first specification: words, operators and
# layouts of other languages, and rules that are given a name. Each message
# has to name what was written and what Tau writes instead.
#

include(add_repl_test)

set(_no_verdict "%[0-9]+: [TF][\r\n]|Assertion|Segmentation fault")

# ── a syntax error of a file is explained as one of the REPL is ─────────────

# The place where the parser gave up is on the second line of the file, in its
# second part, which is read on its own.
add_raw_repl_test(first_program-file_blank_in_an_operator
	"d=$(mktemp -d) && printf 'hour : bv[5] := in console.\\nopen : bv[1] := out console.\\nalways (hour[t] < = 8 -> open[t] = 0).\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; rm -rf $d"
	"3:19.*`<=` is written without a blank in it"
	FAIL_REGEX "Assertion|Segmentation fault" REQUIRES hostfs bv)
add_raw_repl_test(first_program-file_double_equals
	"d=$(mktemp -d) && printf 'pay : bv[1] := in console.\\nbuy : bv[1] := out console.\\nalways (pay[t] = 1\\n  -> buy[t] == 1).\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; rm -rf $d"
	"equality is written with one `=`, as in `x = 1`"
	FAIL_REGEX "Assertion|Segmentation fault" REQUIRES hostfs bv)

# ── operators, words and types of other languages ──────────────────────────

add_repl_test(first_program-value_before_implication
	"sat always (o1[t] -> o2[t] = 1)"
	"`->` joins formulas, and what stands before it is a value: compare it, as in `o1\\[t\\] = 1`"
	FAIL_REGEX "${_no_verdict}")
add_repl_test(first_program-value_after_implication
	"sat always (o1[t] = 1 -> o2[t])"
	"`o2\\[t\\]` is a value, and a formula is expected: compare it, as in `o2\\[t\\] = 1`"
	FAIL_REGEX "${_no_verdict}")
add_repl_test(first_program-single_and_between_comparisons
	"sat always (o1[t] = 1 & o2[t] = 1)"
	"`&` joins the values beside it; two comparisons are joined by `&&`"
	FAIL_REGEX "${_no_verdict}")
add_repl_test(first_program-word_and
	"sat always (o1[t] = 1 and o2[t] = 1)"
	"`and` is no word of Tau: formulas are joined by `&&`"
	FAIL_REGEX "${_no_verdict}")
add_repl_test(first_program-if_then
	"sat always (if o1[t] = 1 then o2[t] = 1)"
	"`if` is no word of Tau: `if A then B` is written `A -> B`"
	FAIL_REGEX "${_no_verdict}")
add_repl_test(first_program-choice_between_values
	"sat always (o1[t]:bv[4] = (i1[t]:bv[1] = 1 ? { 1 } : { 0 }))"
	"`C [?] A : B` chooses between formulas, not between values"
	FAIL_REGEX "${_no_verdict}" REQUIRES bv)
add_repl_test(first_program-type_bool
	"pay : bool := in console"
	"unknown type in stream declaration.*a yes/no value has the type bv\\[1\\]"
	FAIL_REGEX "${_no_verdict}" REQUIRES bv)

# ── a word read letter by letter ───────────────────────────────────────────

# `eventually` is the product of its letters; the message names the word
# before the letters
add_repl_test(first_program-word_eventually
	"sat always (o1[t] = eventually)"
	"`eventually` is read letter by letter, as a product of variables \\(option charvar\\): write `sometimes` \\(or `F`\\)\\. a, e, l, n, t, u, v, y are free variables"
	FAIL_REGEX "${_no_verdict}")
add_repl_test(first_program-word_true
	"sat always (o1[t] = true)"
	"`true` is read letter by letter.*the greatest value of a type is `1`"
	FAIL_REGEX "${_no_verdict}")
# a declared stream without its step
add_multiline_repl_test(first_program-stream_without_step
	"`pay` is read letter by letter, as a product of variables \\(option charvar\\): the stream pay is read at a step, as pay\\[t\\]"
	"pay : bv[1] := out console"
	"sat always (pay = 1)"
	FAIL_REGEX "${_no_verdict}" REQUIRES bv)
# the same in a file, which declares it itself
add_raw_repl_test(first_program-file_stream_without_step
	"d=$(mktemp -d) && printf 'pay : bv[1] := out console.\\nalways (pay = 1 && pay[t] = 1).\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; rm -rf $d"
	"the stream pay is read at a step, as pay\\[t\\]"
	FAIL_REGEX "pay\\[0\\] :=|Assertion|Segmentation fault" REQUIRES hostfs bv)
add_repl_test(first_program-step_in_parentheses
	"sat always (o1(t) = 1)"
	"The value of a stream at a step is written with square brackets, as o1\\[t\\]"
	FAIL_REGEX "${_no_verdict}")
# a product of variables that is meant as one is not called a word
add_repl_test(first_program-product_of_variables
	"sat always (o1[t] = xyz)"
	"x, y, z are free variables"
	FAIL_REGEX "letter by letter|${_no_verdict}")

# Two words of the same letters are one element, with a warning beside the
# answer; as names they are two.
add_repl_test(first_program-sbf_word_warns
	"valid {trade}:sbf = {rated}:sbf"
	"`trade` in an sbf constant is read letter by letter, as t & r & a & d & e.*%1: T[\r\n]"
	FAIL_REGEX "%[0-9]+: F|rror")
add_repl_test(first_program-sbf_word_as_a_name
	"valid {trade}:sbf = {rated}:sbf"
	"%1: F[\r\n]" FLAGS --charvar=false
	FAIL_REGEX "%[0-9]+: T|letter by letter|rror")
add_repl_test(first_program-sbf_product_does_not_warn
	"valid {xyz}:sbf <= {x}:sbf"
	"%1: T[\r\n]" FAIL_REGEX "%[0-9]+: F|letter by letter|rror")

# ── the read before step 0 inside a since ──────────────────────────────────

add_repl_test(first_program-guard_inside_since
	"realizable always ((o2[t]:bv[1] = 0) S (i1[t]:bv[1] = o1[t-2]:bv[1]))"
	"as in \\[t > 1\\] -> [.][.][.], written beside the read: inside the operand of a since, once or until that holds it, not around the operator"
	FAIL_REGEX "${_no_verdict}" REQUIRES bv)

# ── rules with a name, asked about beside a read back ──────────────────────
#
# A call is short for the body of its definition, so each answer is that of
# the formula with the body in its place.

set(_echo_rules "rules() := (always o1[t]:bv[1] = i1[t]:bv[1]) && (always ([t > 0] -> o2[t]:bv[1] = o1[t-1]:bv[1])).")
# o2 repeats the input of the step before, and not that of the same step
add_repl_test(first_program-named_rules_claim_holds
	"${_echo_rules} valid rules() -> (always ([t > 0] -> o2[t]:bv[1] = i1[t-1]:bv[1]))"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|not supported|rror" REQUIRES bv)
add_repl_test(first_program-named_rules_claim_fails
	"${_echo_rules} valid rules() -> (always o2[t]:bv[1] = i1[t]:bv[1])"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|not supported|rror" REQUIRES bv)
add_repl_test(first_program-named_rules_realizable
	"${_echo_rules} realizable rules()"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|not supported|rror" REQUIRES bv)
# nothing says what o1 does in this one, so its first value is free: the
# call alone is started at step 0 as the formula is
add_repl_test(first_program-lone_call_starts_at_zero
	"still() := (always ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1])) && o1[0]:bv[1] = 0 && o1[3]:bv[1] = 1. sat still()"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|not supported|rror" REQUIRES bv)
# a condition with a name, which holds no temporal operator, beside a rule
# that reads back: o1 never changes and is 0 from step 1 on, so also at 0
add_repl_test(first_program-named_condition
	"on() := o1[t]:bv[1] = 1. later() := [t > 0] -> !on(). sat (always later()) && (always ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1])) && (sometimes on())"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|not supported|rror" REQUIRES bv)
# without the rule that o1 never changes, it may be 1 at step 0
add_repl_test(first_program-named_condition_control
	"on() := o1[t]:bv[1] = 1. later() := [t > 0] -> !on(). sat (always later()) && (always ([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1])) && (sometimes on())"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|not supported|rror" REQUIRES bv)
# an argument, and a body that reads back itself
add_repl_test(first_program-argument_beside_read_back
	"kept(x:bv[1]) := [t > 0] -> x = o1[t-1]:bv[1]. sat (always kept(o1[t]:bv[1])) && o1[0]:bv[1] = 0 && o1[5]:bv[1] = 1"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|not supported|rror" REQUIRES bv)
# a value with a name
add_repl_test(first_program-named_value_reads_back
	"before():sbf := o1[t-1]:sbf. sat (always ([t > 0] -> o1[t]:sbf = before())) && o1[0]:sbf = 0 && o1[3]:sbf = 1"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|not supported|rror")
# a body with a temporal operator
add_repl_test(first_program-named_eventuality
	"soon() := sometimes o1[t]:bv[1] = 1. sat (always ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1])) && o1[0]:bv[1] = 0 && soon()"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|not supported|rror" REQUIRES bv)
# the example of the README on a call of a definition, as two commands and
# without a type: a value that never changes is the first one
add_multiline_repl_test(first_program-untyped_rules_defined_a_command_before
	"%[0-9]+: T[\r\n]"
	STDIN "rules() := always ([t > 0] -> o1[t] = o1[t-1])\\nvalid rules() -> (always o1[t] = o1[0])\\nq\\n"
	FAIL_REGEX "%[0-9]+: F|not supported|rror")
# The variable a definition binds is its own, whatever the call around it binds:
# q says that another value than x exists, which holds for every value of sbf.
# With the `w` of the argument read as the `w` of its `ex`, q would say `w != w`.
set(_another "q(x:sbf) := ex w (w:sbf != x). still() := always ([t > 0] -> o1[t]:sbf = o1[t-1]).")
add_repl_test(first_program-argument_named_as_a_bound_variable
	"sat ${_another} (always all w q(w:sbf)) && still()"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|not supported|rror")
add_repl_test(first_program-argument_named_as_a_bound_variable_negated
	"sat ${_another} (always ex w !q(w:sbf)) && still()"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|not supported|rror")
# two definitions that bind the same letter, and no variable in the formula
add_repl_test(first_program-definitions_that_bind_one_letter
	"sat ${_another} p() := ex w q(w:sbf). (always p()) && still()"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|not supported|rror")
# a parameter whose name the body binds again: 1 is not 0, and 0 exists
add_repl_test(first_program-parameter_named_as_a_bound_variable
	"sat z(w:sbf) := w != 0 && ex w (w:sbf = 0). still() := always ([t > 0] -> o1[t]:sbf = o1[t-1]). (always z(1:sbf)) && still()"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|not supported|rror")
# the same in a file, which would be refused as one no program can keep
add_raw_repl_test(first_program-file_argument_named_as_a_bound_variable
	"d=$(mktemp -d) && printf 'q(x:sbf) := ex w (w:sbf != x).\\nheld() := [t > 0] -> o1[t]:sbf = o1[t-1].\\nalways ((all w q(w:sbf)) && held() && ([t = 0] -> o1[t]:sbf = 0)).\\n' > $d/s.tau && printf '\\n\\nq\\n' | ${TAU_RUN} --quit $d/s.tau; rm -rf $d"
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := 0"
	FAIL_REGEX "nrealizable|not supported|rror|Assertion" REQUIRES hostfs)
# A rule whose name also holds a rule that looks back keeps its step beside one
# that reads ahead: o5 follows i2, 1 at the steps 0 and 1, and the update keeps it
# from its second step on. The same without the look back stands in
# test_repl-revision_pointwise.cmake (behind_a_name).
add_multiline_repl_test(first_program-look_back_in_a_name_beside_one_ahead
	"o5\\[0\\] := 1\n.*o5\\[1\\] := 1\n.*o5\\[2\\] := 1\n.*o5\\[3\\] := 1\n.*o5\\[4\\] := 1\n"
	STDIN "r() := G (o5[t]:bv[1] = i2[t]:bv[1]) && G ([t > 0] -> o9[t]:bv[1] = o9[t-1]:bv[1])\\nrun 5 steps G (u[t]:tau = i0[t]:tau) && r() && G (o7[t+1]:bv[1] = i2[t]:bv[1])\\nG ([t > 0] -> o5[t]:bv[1] = o5[t-1]:bv[1])\\n1\\nF\\n1\\nF\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "o5\\[[0-4]\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# a recurrence is no text: its calls stay refused beside a read back
add_repl_test(first_program-recurrence_beside_read_back
	"w[n](x) := [t = 0] || w[n-1](x). w[0](x) := x = 0. sat (always ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf)) && (always w[2](o1[t]:sbf))"
	"the call of an indexed definition such as `f.n.[(]x[)]` is not supported yet"
	FAIL_REGEX "${_no_verdict}")
# A file runs its named rules: o1 gives back the input of the step before.
add_raw_repl_test(first_program-file_runs_named_rules
	"d=$(mktemp -d) && printf 'ask : bv[1] := in console.\\nsay : bv[1] := out console.\\nechoed() := [t > 0] -> say[t] = ask[t-1].\\nalways (echoed() && ([t = 0] -> say[t] = 0)).\\n' > $d/s.tau && printf '1\\n0\\n1\\n' | ${TAU_RUN} --quit $d/s.tau; rm -rf $d"
	"say\\[0\\] *:= 0.*say\\[1\\] *:= ({ )?1.*say\\[2\\] *:= 0"
	FAIL_REGEX "not supported|Assertion|Segmentation fault" REQUIRES hostfs bv)

# ── what a run says about the values it read ───────────────────────────────

# Values from a pipe go to the inputs in the order of their names, not in that
# of the declarations: each is shown after the stream that took it, on a line
# of its own, also the one that does not fit.
if(NOT EMSCRIPTEN)
	set(_pay_file "pay : bv[4] := in console.\\nask : bv[1] := in console.\\nok : bv[4] := out console.\\nalways (ask[t] = 1 ? ok[t] = pay[t] : ok[t] = { 0 }).\\n")
	add_raw_repl_test(first_program-piped_values_are_shown
		"d=$(mktemp -d) && printf '${_pay_file}' > $d/s.tau && printf '1\\n5\\n0\\n6\\n' | ${TAU_RUN} --quit $d/s.tau; rm -rf $d"
		"ask\\[0\\] := 1\npay\\[0\\] := 5\nok\\[0\\] *:= 5\n.*ask\\[1\\] := 0\npay\\[1\\] := 6\nok\\[1\\] *:= 0\n"
		FAIL_REGEX "Assertion|Segmentation fault" REQUIRES hostfs bv)
	# asked again, and the next line is read: 1
	add_raw_repl_test(first_program-piped_value_that_does_not_fit_is_shown
		"d=$(mktemp -d) && printf '${_pay_file}' > $d/s.tau && printf '5\\n1\\n' | ${TAU_RUN} --quit $d/s.tau 2>&1; rm -rf $d"
		"ask\\[0\\] := 5\n.*the value does not fit in the width.*ask\\[0\\] := 1\n"
		FAIL_REGEX "Assertion|Segmentation fault" REQUIRES hostfs bv)
endif()

# A file with a line only for each step that asks: step 3 asks for the fourth line, and the run ends there.
add_raw_repl_test(first_program-a_run_ends_at_the_step_that_finds_no_line
	"d=$(mktemp -d) && printf '1\\n0\\n0\\n1\\n1\\n' > $d/ask && printf '0\\n1\\n0\\n' > $d/pay && printf 'ask : bv[1] := in file(\"%s/ask\")\\npay : bv[1] := in file(\"%s/pay\")\\nok : bv[1] := out console\\nrun 5 steps always (ask[t] = 1 ? ok[t] = pay[t] : ok[t] = 0)\\nvalid T\\nq\\n' $d $d | ${TAU_RUN}; rm -rf $d"
	"ok\\[0\\] *:= 0\n.*ok\\[2\\] *:= 0\n.*%1: T"
	FAIL_REGEX "ok\\[3\\]|Assertion|Segmentation fault" REQUIRES hostfs bv)
# The run says which file has no row, before the question of a run without a number of steps.
# all_rows_read: a run that needs no more rows than there are says nothing.
add_raw_repl_test(first_program-a_file_at_its_end_is_named
	"d=$(mktemp -d) && printf '1\\n0\\n0\\n1\\n1\\n' > $d/ask && printf '0\\n1\\n0\\n' > $d/pay && printf 'ask : bv[1] := in file(\"%s/ask\")\\npay : bv[1] := in file(\"%s/pay\")\\nok : bv[1] := out console\\nrun 5 steps always (ask[t] = 1 ? ok[t] = pay[t] : ok[t] = 0)\\nvalid T\\nq\\n' $d $d | ${TAU_RUN}; rm -rf $d"
	"ok\\[2\\] *:= 0\n.*the run cannot go on: the file \"[^\"]*/pay\" of `pay` has no row for step 3[^\r\n]*[\r\n].*%1: T"
	FAIL_REGEX "ok\\[3\\]|Assertion|Segmentation fault" REQUIRES hostfs bv)
add_raw_repl_test(first_program-a_file_at_its_end_is_named_before_the_question
	"d=$(mktemp -d) && printf '1\\n0\\n0\\n1\\n1\\n' > $d/ask && printf '0\\n1\\n0\\n' > $d/pay && printf 'ask : bv[1] := in file(\"%s/ask\")\\npay : bv[1] := in file(\"%s/pay\")\\nok : bv[1] := out console\\nrun always (ask[t] = 1 ? ok[t] = pay[t] : ok[t] = 0)\\nq\\nvalid T\\nq\\n' $d $d | ${TAU_RUN}; rm -rf $d"
	"ok\\[2\\] *:= 0\n.*the run cannot go on: the file \"[^\"]*/pay\" of `pay` has no row for step 3[^\r\n]*[\r\n].*continue.*%1: T"
	FAIL_REGEX "ok\\[3\\]|Assertion|Segmentation fault" REQUIRES hostfs bv)
add_raw_repl_test(first_program-a_file_at_its_end_is_not_named_where_all_rows_are_read
	"d=$(mktemp -d) && printf '1\\n0\\n0\\n1\\n1\\n' > $d/ask && printf '0\\n1\\n0\\n' > $d/pay && printf 'ask : bv[1] := in file(\"%s/ask\")\\npay : bv[1] := in file(\"%s/pay\")\\nok : bv[1] := out console\\nrun 3 steps always (ask[t] = 1 ? ok[t] = pay[t] : ok[t] = 0)\\nvalid T\\nq\\n' $d $d | ${TAU_RUN}; rm -rf $d"
	"ok\\[2\\] *:= 0\n.*%1: T"
	FAIL_REGEX "cannot go on|Assertion|Segmentation fault" REQUIRES hostfs bv)
# The value typed for the console is good: it is not asked for again, for the file ends the run.
add_raw_repl_test(first_program-a_console_value_beside_a_file_at_its_end
	"d=$(mktemp -d) && printf '1\\n0\\n' > $d/b && printf 'a : bv[1] := in console\\nb : bv[1] := in file(\"%s/b\")\\no : bv[1] := out console\\nrun always o[t] = a[t] & b[t]\\n1\\n1\\n1\\nq\\nvalid T\\nq\\n' $d | ${TAU_RUN}; rm -rf $d"
	"a\\[2\\][^\r\n]*[\r\n]+the run cannot go on: the file \"[^\"]*/b\" of `b` has no row for step 2[^\r\n]*[\r\n].*continue.*%1: T"
	FAIL_REGEX "a\\[2\\].*a\\[2\\]|Assertion|Segmentation fault" REQUIRES hostfs bv)
add_raw_repl_test(first_program-a_console_value_beside_a_file_at_its_end_in_five_steps
	"d=$(mktemp -d) && printf '1\\n0\\n' > $d/b && printf 'a : bv[1] := in console\\nb : bv[1] := in file(\"%s/b\")\\no : bv[1] := out console\\nrun 5 steps always o[t] = a[t] & b[t]\\n1\\n1\\n1\\nvalid T\\nq\\n' $d | ${TAU_RUN}; rm -rf $d"
	"a\\[2\\][^\r\n]*[\r\n]+the run cannot go on: the file \"[^\"]*/b\" of `b` has no row for step 2[^\r\n]*[\r\n].*%1: T"
	FAIL_REGEX "a\\[2\\].*a\\[2\\]|Assertion|Segmentation fault" REQUIRES hostfs bv)
# read only where asked: a line that is passed over does not go to the next step
add_raw_repl_test(first_program-a_line_that_is_passed_over_is_not_kept
	"d=$(mktemp -d) && printf '1\\n0\\n0\\n1\\n1\\n' > $d/ask && printf '0\\n1\\n1\\n1\\n0\\n' > $d/pay && printf 'ask : bv[1] := in file(\"%s/ask\")\\npay : bv[1] := in file(\"%s/pay\")\\nok : bv[1] := out console\\nrun 5 steps always (ask[t] = 1 ? ok[t] = pay[t] : ok[t] = 0)\\nq\\n' $d $d | ${TAU_RUN}; rm -rf $d"
	"ok\\[0\\] *:= 0\n.*ok\\[1\\] *:= 0\n.*ok\\[2\\] *:= 0\n.*ok\\[3\\] *:= 1\n.*ok\\[4\\] *:= 0\n"
	FAIL_REGEX "Error|Assertion|Segmentation fault" REQUIRES hostfs bv)

# ── the examples of docs/first_hour.md ─────────────────────────────────────

set(_first_hour "${CMAKE_SOURCE_DIR}/examples/first_hour")
set(_example_fail "not supported|Syntax Error|Incompatible|Assertion|Segmentation fault")
# Whoever gets in at 3 is a guard only once role 3 is spoken of. The door
# stays shut for staff at 3, opens for staff at 9 and for a guard at 3.
add_raw_repl_test(first_program-example_door
	"${TAU_RUN} -b false < \"${_first_hour}/door.repl\""
	"%1: T[\r\n].*%2: F[\r\n].*%3: T[\r\n].*open\\[0\\] := 0.*open\\[1\\] := ({ )?1.*open\\[2\\] := ({ )?1"
	FAIL_REGEX "${_example_fail}" SPEC "${_first_hour}/door.repl" REQUIRES bv hostfs)
# 200 + 156 is 100 over 8 bits, and is not once the sum has its own width
add_raw_repl_test(first_program-example_budget
	"${TAU_RUN} -b false < \"${_first_hour}/budget.repl\""
	"%1: F[\r\n].*overflow: off.*%2: T[\r\n].*%[0-9]+: T[\r\n].*%[0-9]+: T[\r\n]"
	FAIL_REGEX "${_example_fail}" SPEC "${_first_hour}/budget.repl" REQUIRES bv hostfs)
add_raw_repl_test(first_program-example_purchase
	"${TAU_RUN} -b false < \"${_first_hour}/purchase.repl\""
	"%1: T[\r\n].*%[0-9]+: T[\r\n].*%[0-9]+: T[\r\n].*%[0-9]+: F[\r\n]"
	FAIL_REGEX "${_example_fail}" SPEC "${_first_hour}/purchase.repl" REQUIRES bv hostfs)
# 40 passes, 90 is over the limit, 20 has no majority, 30 passes
add_raw_repl_test(first_program-example_club
	"${TAU_RUN} -b false < \"${_first_hour}/club.repl\""
	"fee\\[0\\] := ({ )?10.*fee\\[1\\] := ({ )?40.*fee\\[2\\] := ({ )?40.*fee\\[3\\] := ({ )?40.*Updated specification[^\n]*{ 30 }"
	FAIL_REGEX "${_example_fail}" SPEC "${_first_hour}/club.repl" REQUIRES bv hostfs)
