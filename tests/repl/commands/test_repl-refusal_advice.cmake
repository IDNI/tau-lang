#
# What a refusal, a hint or a note advises works when it is typed: each case
# types the slip, then the advice, and wants the answer of the advice.
# docs/design/messages.md has the rules the messages follow.
#

include(add_repl_test)

# --- lines kept as a formula that were meant for a command ------------------

add_multiline_repl_test(refusal_advice-misspelled_command
	"`satt` is no command; did you mean `sat`.*%2: T[\r\n]"
	"satt x = 0" "sat ex x:sbf x = 0"
	FAIL_REGEX "%2: F")
add_multiline_repl_test(refusal_advice-command_of_other_programs
	"`check` is no command; did you mean `sat`.*%2: T[\r\n]"
	"check x = 0" "sat ex x:sbf x = 0"
	FAIL_REGEX "%2: F")
add_multiline_repl_test(refusal_advice-exit_is_quit
	"`exit` is no command; did you mean `quit`"
	"exit" "quit" "sat T"
	FAIL_REGEX "%2: T")
add_multiline_repl_test(refusal_advice-help_on_an_unknown_word
	"there is no help on `nonsense` [(]`help` lists the commands[)].*normalize"
	"help nonsense" "help"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-set_without_a_value
	"`set time-limit` gives no value, as `set time-limit <value>` does [(]`get` lists the options and their values[)].*time-limit: 60000"
	"set time-limit" "set time-limit 60000" "get"
	NO_FAIL_REGEX)
# control: a formula that begins with no command says nothing
add_repl_test(refusal_advice-a_formula_is_kept_without_a_note
	"rain = 0" "%1: rain = 0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|did you mean|stored as")

# --- options -----------------------------------------------------------------

add_multiline_repl_test(refusal_advice-misspelled_option
	"Unknown option [(]name=time-limt[)][^%]*did you mean `time-limit`.*time-limit: *5"
	"set time-limt 5" "set time-limit 5"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-option_of_another_kind_of_value
	"`time-limit` takes a whole number.*time-limit: *5"
	"set time-limit soon" "set time-limit 5"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-option_names_its_words
	"value=terms expected=[^)]*subformulas[^)]*[)].*ltl-propositions: *subformulas"
	"set ltl-propositions terms" "set ltl-propositions subformulas"
	NO_FAIL_REGEX)
add_raw_repl_test(refusal_advice-misspelled_option_of_the_command_line
	"${TAU_RUN} --time-limt 5 -e 'sat T' 2>&1; ${TAU_RUN} --time-limit 5 -e 'sat T' 2>&1"
	"did you mean `time-limit`.*%1: T[\r\n]"
	NO_FAIL_REGEX)
# the wrong name behind a value or a command is found as well
add_raw_repl_test(refusal_advice-misspelled_option_behind_others
	"${TAU_RUN} --severity error --time-limt 5 2>&1; ${TAU_RUN} -e help --time-limt 5 2>&1; echo end"
	"did you mean `time-limit`[^`]*[(]name=--time-limt[)][^`]*did you mean `time-limit`"
	NO_FAIL_REGEX)

# --- constants ---------------------------------------------------------------

add_multiline_repl_test(refusal_advice-number_past_its_width
	"as a constant of type bv\\[4\\], which is a number from 0 to 15.*%1: T[\r\n]"
	"sat ex x x = {17}:bv[4]" "sat ex x x = {15}:bv[4]"
	FAIL_REGEX "failed for its type|%1: F" REQUIRES bv)
add_multiline_repl_test(refusal_advice-number_below_its_width
	"as a constant of type int\\[4\\], which is a number from -8 to 7.*%1: T[\r\n]"
	"sat ex x x = {-9}:int[4]" "sat ex x x = {-8}:int[4]"
	FAIL_REGEX "failed for its type|%1: F" REQUIRES bv)
add_multiline_repl_test(refusal_advice-qint_constant
	"as a constant of type qint, which is an interval of rationals such as \\[0, 1\\).*%1: T[\r\n]"
	"sat ex x x = {[2, 1)}:qint" "sat ex x x = {[0, 1)}:qint"
	FAIL_REGEX "failed for its type|%1: F" REQUIRES qint)
add_multiline_repl_test(refusal_advice-qlt_constant
	"as a constant of type qlt, which is a rational such as 3/2, or a name.*%1: T[\r\n]"
	"sat ex x x = {3/0}:qlt" "sat ex x x = {3/2}:qlt"
	FAIL_REGEX "failed for its type|%1: F" REQUIRES qlt)
add_multiline_repl_test(refusal_advice-hsb_constant
	"as a constant of type hsb, which is a linear condition such as x\\[0\\] < 1.*%1: T[\r\n]"
	"sat ex x x = {3}:hsb" "sat ex x x = {x[0] < 1}:hsb"
	FAIL_REGEX "failed for its type|%1: F" REQUIRES hsb)
add_multiline_repl_test(refusal_advice-number_read_as_a_specification
	"a constant of another type is written with its type, as in { 3 }:bv\\[8\\].*%1: T[\r\n]"
	"sat ex x x = {3}" "sat ex x x = {3}:bv[8]"
	FAIL_REGEX "failed for its type|%1: F" REQUIRES bv)

# --- formulas and values -----------------------------------------------------

add_multiline_repl_test(refusal_advice-formulas_compared_as_values
	"two formulas are compared by `<->`.*%1: T[\r\n]"
	"valid T = T" "valid T <-> T"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-chained_comparison
	"a comparison has two sides: `a = b = c` is written `a = b && b = c`.*%1: T[\r\n]"
	"sat ex x, y:sbf x = y = 0" "sat ex x, y:sbf (x = y && y = 0)"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-condition_on_the_step
	"`\\[[.][.][.]\\]` holds one comparison of the step t with a number.*%1: T[\r\n]"
	"sat G ([t > 0 && t < 5] -> o1[t]:sbf = 0)"
	"sat G ([t > 0] && [t < 5] -> o1[t]:sbf = 0)"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-always_ends_before_the_implication
	"too open[.][^\r\n]*Here `G` ends before the `->`: `G [(][.][.][.] -> [.][.][.][)]` covers both sides.*%1: T[\r\n]"
	"sat G [t > 0] -> o1[t]:sbf = o1[t-1]"
	"sat G ([t > 0] -> o1[t]:sbf = o1[t-1])"
	NO_FAIL_REGEX)
# control: no G ends early here, so nothing is said about one
add_repl_test(refusal_advice-open_formula_without_an_always
	"sat o1[t]:sbf = 0" "Specification is too open"
	FAIL_REGEX "ends before|%1:")

# A definition is a formula or a value, and a call of it stands for one.
add_multiline_repl_test(refusal_advice-formula_called_as_a_value
	"its definition is a formula, true or false, and the call stands where a value is expected.*%1: T[\r\n]"
	"p(x:sbf) := x = 0" "sat ex y:sbf p(y) = 0" "sat ex y:sbf p(y)"
	FAIL_REGEX "%1: F")
# The call of a function was read as a formula: sat, valid and realizable
# said UNKNOWN, and normalize gave `y = 0 && y'`.
add_multiline_repl_test(refusal_advice-value_called_as_a_formula
	"is a value, and a formula compares values, as in.*%1: T[\r\n]"
	"f(x:sbf) := x'" "sat ex y:sbf f(y)" "sat ex y:sbf f(y) = 0"
	FAIL_REGEX "UNKNOWN|%1: F")
add_multiline_repl_test(refusal_advice-value_called_as_a_formula_valid
	"is a value, and a formula compares values, as in.*%1: F[\r\n]"
	"f(x:sbf) := x'" "valid all y:sbf (f(y) -> y = 0)"
	"valid all y:sbf (f(y) = 0 -> y = 0)"
	FAIL_REGEX "UNKNOWN|%1: T")
add_multiline_repl_test(refusal_advice-value_called_as_a_formula_realizable
	"is a value, and a formula compares values, as in.*%1: T[\r\n]"
	"f(x:sbf) := x'" "realizable G f(o1[t]:sbf)"
	"realizable G f(o1[t]:sbf) = 0"
	FAIL_REGEX "UNKNOWN|%1: F")
add_multiline_repl_test(refusal_advice-value_called_as_a_formula_normalize
	"is a value, and a formula compares values, as in"
	"f(x:sbf) := x'" "normalize f(y:sbf) && y = 0"
	FAIL_REGEX "%1:")
# control: a call that is all of the argument is a term, which normalize takes
add_multiline_repl_test(refusal_advice-value_normalized_alone
	"%1: y:sbf'"
	"f(x:sbf) := x'" "normalize f(y:sbf)")
add_multiline_repl_test(refusal_advice-value_as_a_set_of_programs
	"p is no tau constant: a set of programs is built of constants such as {G o1\\[t\\]:sbf = 0}:tau, and a formula compares values, as in p = 0.*%1: T[\r\n].*%1: T[\r\n]"
	"sat p" "sat {G o1[t]:sbf = 0}:tau" "sat ex p p = 0"
	FAIL_REGEX "Error|%1: F")

# --- quantifiers and time ----------------------------------------------------

add_multiline_repl_test(refusal_advice-quantifier_around_time
	"inside the operator, as in `G [(]ex x [.][.][.][)]`, x may differ from step to step, and <:x> in place of `ex x` is one value.*%1: T[\r\n].*%1: T[\r\n]"
	"sat ex x:sbf G o1[t] = x" "sat G (ex x:sbf o1[t] = x)"
	"sat G o1[t]:sbf = <:x>"
	FAIL_REGEX "UNKNOWN|%1: F")

# --- substitution ------------------------------------------------------------

add_multiline_repl_test(refusal_advice-inst_replaces_variables_only
	"inst replaces a variable, and `1` is none[.] Use subst to replace it.*%1: x = y"
	"inst x = 1 [1 / y]" "subst x = 1 [1 / y]"
	NO_FAIL_REGEX)
add_repl_test(refusal_advice-bound_variable_is_not_replaced
	"subst ex x x = 0 [x / y]"
	"a quantifier binds `x`, and only a free variable is replaced"
	NO_FAIL_REGEX)

# --- a run -------------------------------------------------------------------

# A refused input says what the stream takes and, once, how the run ends.
add_multiline_repl_test(refusal_advice-refused_input_and_the_way_out
	"takes a number from 0 to 15.*the run is still reading values: `quit[.]` ends it.*%1: T[\r\n]"
	"run G (o1[t]:bv[4] = i1[t]:bv[4])" "17" "quit." "sat T"
	NO_FAIL_REGEX REQUIRES bv)
# control: an accepted input says nothing of it
add_multiline_repl_test(refusal_advice-accepted_input_says_nothing_of_the_end
	"o1\\[0\\] := 7"
	"run 1 step G (o1[t]:bv[4] = i1[t]:bv[4])" "7"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|still reading" REQUIRES bv)
# The lines on the work of the engine belong to the benchmarks.
add_repl_test(refusal_advice-no_fixpoint_lines_without_benchmarks
	"run 1 step G (o1[t]:sbf = 0)" "o1\\[0\\] := 0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|reached fixpoint"
	FLAGS --benchmarks false NO_TRACE)
add_repl_test(refusal_advice-no_fixpoint_lines_after_set_benchmarks_off
	"set benchmarks off. run 1 step G (o1[t]:sbf = 0)" "o1\\[0\\] := 0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|reached fixpoint" NO_TRACE)
add_repl_test(refusal_advice-fixpoint_lines_with_benchmarks
	"run 1 step G (o1[t]:sbf = 0)" "reached fixpoint after.*o1\\[0\\] := 0"
	NO_TRACE)

# --- a number of several digits ----------------------------------------------

# the parser takes the 1 of 10 and stops behind it
add_multiline_repl_test(refusal_advice-number_that_begins_with_one
	"written in braces with its type, as { 10 }:bv.8.*%1: T[\r\n]"
	"sat ex x:bv[8] x = 10"
	"sat ex x:bv[8] x = { 10 }:bv[8]"
	NO_FAIL_REGEX REQUIRES bv)

# --- a recursive definition beside a read back -------------------------------

add_multiline_repl_test(refusal_advice-recursive_call_beside_a_read_back
	"the call of an indexed definition such as `f.n.[(]x[)]` is not supported yet where an earlier step is read.*write its body in place of the call.*%1: T[\r\n]"
	"h[0](x:sbf) := o1[t]:sbf = x"
	"h[n](x:sbf) := h[n-1](x) && o2[t]:sbf = x"
	"sat G ([t > 0] -> o3[t]:sbf = o3[t-1]) && G h[1](0:sbf)"
	"sat G ([t > 0] -> o3[t]:sbf = o3[t-1]) && G (o1[t]:sbf = 0 && o2[t]:sbf = 0)"
	NO_FAIL_REGEX REQUIRES ltlsynt)

# --- files -------------------------------------------------------------------

add_raw_repl_test(refusal_advice-command_in_a_specification_file
	"d=$(mktemp -d) && printf 'sat G (o1[t]:sbf = 0 0)\\n' > \"$d/s.tau\" && ${TAU_RUN} \"$d/s.tau\" < /dev/null 2>&1; ${TAU_RUN} -e 'sat G (o1[t]:sbf = 0)' 2>&1; rm -rf \"$d\""
	"`sat` is a command of the REPL, and a specification holds formulas only: `tau -e \"sat [.][.][.]\"` runs the command.*%1: T[\r\n]"
	NO_FAIL_REGEX REQUIRES hostfs)
# `set charvar off.` parses, as a product of variables; an option of a file is
# given beside it.
add_raw_repl_test(refusal_advice-option_in_a_specification_file
	"d=$(mktemp -d) && printf 'G (o1[t]:sbf = 0).\\nset charvar off.\\n' > \"$d/s.tau\" && ${TAU_RUN} \"$d/s.tau\" < /dev/null 2>&1; printf 'G (o1[t]:sbf = 0).\\n' > \"$d/g.tau\" && ${TAU_RUN} --charvar off \"$d/g.tau\" < /dev/null 2>&1; rm -rf \"$d\""
	"a term is none.*`set` is a command of the REPL, and a specification holds formulas only: an option is given beside the file, as in `tau --time-limit 5 FILE`.*o1\\[0\\] := 0"
	NO_FAIL_REGEX REQUIRES hostfs)
add_raw_repl_test(refusal_advice-empty_specification_file
	"d=$(mktemp -d) && : > \"$d/empty.tau\" && ${TAU_RUN} \"$d/empty.tau\" 2>&1; echo \"rc=$?\"; rm -rf \"$d\""
	"Spec file is empty: .*empty.tau.*rc=0" NO_FAIL_REGEX REQUIRES hostfs)

# --- solve and recurrences ---------------------------------------------------

add_multiline_repl_test(refusal_advice-solve_names_the_types_of_the_build
	"solve names a type this build does not have [(]value=bool expected=[^)]*sbf[^)]*[)].*x := "
	"solve --bool (x = 0)" "solve --sbf (x = 0)"
	NO_FAIL_REGEX)

# --- tuples ------------------------------------------------------------------

add_multiline_repl_test(refusal_advice-member_below_a_value
	"the member holds a value, not a tuple: it has no members of its own [(]value=x[.]a[)].*%1: T[\r\n]"
	"type P = {a:sbf}. sat ex x:P x.a.b = 0" "type P = {a:sbf}. sat ex x:P x.a = 0"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-member_of_a_variable_of_a_plain_type
	"the variable has no members: its type is a name for a type of values, not a tuple [(]value=x type name=A[)].*%1: T[\r\n]"
	"type A = sbf. sat ex x:A x.b = 0" "type A = sbf. sat ex x:A x = 0"
	NO_FAIL_REGEX)
# A refused tuple shows the form of a value; one of that form is read.
add_multiline_repl_test(refusal_advice-tuple_input_shows_its_form
	"tuple value: unknown key [(]name=b path=[)].*expected={a:\"[.][.][.]\"}.*o\\[0\\] := { a: \"0\" }"
	"type P = {a:sbf}" "i:P := in console" "o:P := out console"
	"run 1 steps o[0]=i[0]" "{b:\"0\"}" "{a:\"0\"}" "q"
	NO_FAIL_REGEX)

# --- the reason alone --------------------------------------------------------

# The check that finds the reason gives it, and no line after it says only
# that there was one.
add_multiline_repl_test(refusal_advice-reason_without_a_semantic_error_line
	"Index in recurrence relation is negative.*%1: T[\r\n]"
	"f[-1](x) := x" "sat T"
	FAIL_REGEX "semantic error")
add_multiline_repl_test(refusal_advice-part_beside_a_temporal_operator
	"write `G [(][.][.][.][)]` around this part, or use an absolute step.*%1: T[\r\n].*%1: T[\r\n]"
	"q() := o1[t]:sbf = 0 || F (o2[t]:sbf = 1)" "sat G (q())" "reset"
	"sat (G o1[t]:sbf = 0) || F (o2[t]:sbf = 1)"
	"sat o1[0]:sbf = 0 || F (o2[t]:sbf = 1)"
	FAIL_REGEX "semantic error")
add_multiline_repl_test(refusal_advice-index_of_a_call_is_a_number
	"an index in a formula is a number, as in f.3.[(]x[)][^%]*[(]value=.n.[)].*%1: y:sbf = 0[\r\n]"
	"f[n](x:sbf) := x = 0" "n f[n](y:sbf)" "n f[3](y:sbf)"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-call_without_an_index_at_initial_rules
	"write the index of the call, as in f.0.[(]x[)]: without one it asks for a fixed point.*%1: F[\r\n]"
	"h[0](y:sbf) := y = 0" "n h(1:sbf)" "n h[0](1:sbf)"
	NO_FAIL_REGEX)

# --- lines laid out as in other languages ------------------------------------

add_multiline_repl_test(refusal_advice-quantifier_with_a_colon
	"the formula of a quantifier follows its variables without a `:`, as in `ex x, y [(][.][.][.][)]`.*%1: T[\r\n]"
	"sat ex x, y: x = y" "sat ex x, y (x = y)"
	NO_FAIL_REGEX)
# the `:` reads as a type here, and no syntax error comes
add_multiline_repl_test(refusal_advice-quantifier_with_a_colon_read_as_a_type
	"x: the type x is not one of [^\r\n]*without a `:`, as in `all x [(][.][.][.][)]`.*%1: T[\r\n]"
	"sat all x: x = x" "sat all x (x = x)"
	FAIL_REGEX "declare it first")
add_multiline_repl_test(refusal_advice-quantifier_that_ends_at_a_dot
	"`ex x` stands without its formula, which follows the variable without a dot, as in `ex x [(][.][.][.][)]`.*%2: T[\r\n]"
	"sat ex x. x = 0" "sat ex x (x = 0)"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-true_is_t
	"`true` is no word of Tau: the true formula is `T`.*%1: T[\r\n]"
	"sat true" "sat T"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-steps_without_the_word
	"the number of steps is followed by the word `steps`: `run 3 steps [.][.][.]`.*o1.2. := 0"
	"run 3 G (o1[t]:sbf = 0)" "run 3 steps G (o1[t]:sbf = 0)"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-stream_declared_at_a_step
	"a stream is declared by its name, without a step: `x:sbf := in [.][.][.]`.*%1: T[\r\n]"
	"x[t]:sbf := in console" "x:sbf := in console" "sat G (x[t] = x[t])"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-stream_without_a_direction
	"a stream is declared with its direction, as in `x := in console` or `x := out console`.*%1: T[\r\n]"
	"x := console" "x := in console" "sat G (x[t] = x[t])"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-file_name_in_quotes
	"the name of a file is written in double quotes, as in `file[(]\"data[.]txt\"[)]`.*.1. x:sbf := in file"
	"x:sbf := in file(data.txt)" "x:sbf := in file(\"data.txt\")"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-formulas_joined_by_a_comma
	"formulas are joined by `&&` [(]and[)] or `[|][|]` [(]or[)], not by `,`.*%1: T[\r\n]"
	"sat G (o1[t]:sbf = 0, o2[t]:sbf = 0)" "sat G (o1[t]:sbf = 0 && o2[t]:sbf = 0)"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-width_without_brackets
	"o1: the type bv8 is not one of [^\r\n]*; did you mean bv.8..*%1: T[\r\n]"
	"sat G (o1[t]:bv8 = 1)" "sat G (o1[t]:bv[8] = 1)"
	FAIL_REGEX "declare it first" REQUIRES bv)
add_multiline_repl_test(refusal_advice-type_without_its_width
	"The type needs a parameter, as in bv.8.[.].*%1: T[\r\n]"
	"sat ex x:bv x = 0" "sat ex x:bv[8] x = 0"
	NO_FAIL_REGEX REQUIRES bv)
add_multiline_repl_test(refusal_advice-step_compared_without_brackets
	"the step t is compared in square brackets, as in `.t > 3.`.*%1: T[\r\n]"
	"sat G (t > 3 -> o1[t]:sbf = 0)" "sat G ([t > 3] -> o1[t]:sbf = 0)"
	NO_FAIL_REGEX)
# 0 is a value of every type, so t is read as a variable here
add_multiline_repl_test(refusal_advice-step_compared_with_0_without_brackets
	"The step t is compared in square brackets, as in `.t > 0.`.*%1: T[\r\n]"
	"sat G (t > 0 -> o1[t]:sbf = 0)" "sat G ([t > 0] -> o1[t]:sbf = 0)"
	NO_FAIL_REGEX)

# --- the names of the line itself are no words of other languages ------------

# control: a function the user calls `implies` is not called no word of Tau,
# and a variable t is not taken for the step
add_repl_test(refusal_advice-a_function_named_as_a_foreign_word
	"implies(a:sbf, b:sbf) := a' | b. sat ex x:sbf (implies(x, 0) = 0 && x = )"
	"hint: a term is expected after '='"
	FAIL_REGEX "no word of Tau")
add_repl_test(refusal_advice-a_variable_named_t
	"sat ex t:bv[8] t = 3"
	"is written in braces with its type, as { 3 }:bv.8."
	FAIL_REGEX "square brackets" REQUIRES bv)
add_multiline_repl_test(refusal_advice-number_in_the_width_of_the_line
	"is written in braces with its type, as { 3 }:bv.4.,.*%1: T[\r\n]"
	"sat ex x:bv[4] x <= 3" "sat ex x:bv[4] x <= { 3 }:bv[4]"
	NO_FAIL_REGEX REQUIRES bv)
add_multiline_repl_test(refusal_advice-misspelled_type_behind_a_blank
	"the type sfb is not one of [^\r\n]*; did you mean sbf[?].*%1: T[\r\n]"
	"sat ex x: sfb x = 0" "sat ex x: sbf x = 0"
	FAIL_REGEX "without a `:`")
add_multiline_repl_test(refusal_advice-yes_no_type
	"the type bool is not one of [^\r\n]*a yes/no value has the type bv.1..*%1: T[\r\n]"
	"sat ex x: bool x = 0" "sat ex x: bv[1] x = 0"
	FAIL_REGEX "without a `:`" REQUIRES bv)
add_multiline_repl_test(refusal_advice-comparison_sign_with_a_blank
	"`<=` is written without a blank in it.*%1: T[\r\n]"
	"sat ex x:bv[4] x < = { 3 }" "sat ex x:bv[4] x <= { 3 }"
	NO_FAIL_REGEX REQUIRES bv)

# --- a value where a formula is expected -------------------------------------

add_multiline_repl_test(refusal_advice-temporal_operator_over_a_value
	"`G` takes a formula, and a value follows it: compare the value, as in `G o1.t. = 0`.*%1: T[\r\n]"
	"sat G o1[t]" "sat G o1[t] = 0"
	FAIL_REGEX "no tau constant")
add_multiline_repl_test(refusal_advice-quantifier_over_a_value
	"`ex x` takes a formula, and a value follows it: compare the value, as in `ex x x = 0`.*%1: T[\r\n]"
	"sat ex x x" "sat ex x x = 0"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-quantifier_without_its_formula
	"`ex x:sbf` stands without its formula, which names the variable again, as in `ex x:sbf x = 0`.*%1: T[\r\n]"
	"sat ex x:sbf = 0" "sat ex x:sbf x = 0"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-tuple_type_at_the_quantifier
	"The type of a tuple is written where a quantifier binds it, as in `ex x:K [.][.][.]`.*%1: T[\r\n]"
	"type K = {a:sbf}" "sat ex x x.a = 0" "sat ex x:K x.a = 0"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-formulas_joined_by_a_single_and
	"`&` joins values, and a formula stands before it: formulas are joined by `&&`.*%1: T[\r\n]"
	"sat (o1[0]:sbf = 0) & (o2[0]:sbf = 0)" "sat (o1[0]:sbf = 0) && (o2[0]:sbf = 0)"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-definition_with_let
	"a definition is written without `let`, as in `f[(]x[)] := [.][.][.]`.*.1. f"
	"let f(x) := x" "f(x) := x"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-formulas_joined_by_the_word_and
	"`and` is no word of Tau: formulas are joined by `&&`.*%1: T[\r\n]"
	"sat (o1[0]:sbf = 0) and (o2[0]:sbf = 0)" "sat (o1[0]:sbf = 0) && (o2[0]:sbf = 0)"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-eventually_is_sometimes
	"`eventually` is no word of Tau: write `sometimes` [(]or `F`[)].*%1: T[\r\n]"
	"sat eventually o1[t]:sbf = 0" "sat sometimes o1[t]:sbf = 0"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-number_beside_a_signed_type
	"is written in braces, as { 5 } beside a stream, a variable.*%1: T[\r\n]"
	"sat ex x:int[8] x = 5" "sat ex x:int[8] x = { 5 }"
	NO_FAIL_REGEX REQUIRES bv)
# Under `overflow off` a sum of two bv[4] reaches 20, so the hint must not say
# that 20 does not fit.
add_multiline_repl_test(refusal_advice-number_beside_a_sum_without_overflow
	"as { 20 } beside a stream, a variable.*%1: T[\r\n]"
	"overflow off" "sat ex x:bv[4], y:bv[4] x + y = 20"
	"sat ex x:bv[4], y:bv[4] x + y = { 20 }"
	FAIL_REGEX "does not fit" REQUIRES bv)
# `not` behind the ':' of a quantifier is no type to declare. Two slips in one
# line, each named in its turn.
add_multiline_repl_test(refusal_advice-quantifier_with_a_colon_before_a_foreign_word
	"variables without a `:`, as in `ex x [(][.][.][.][)]`.*`not` is no word of Tau.*%1: T[\r\n]"
	"sat ex x: not (x = 0)" "sat ex x not (x = 0)" "sat ex x !(x = 0)"
	FAIL_REGEX "type not = ")
# A step bracket that is not closed; the session goes on.
add_multiline_repl_test(refusal_advice-stream_declared_at_an_open_step
	"the '[[]' at 1:2 is not closed, and a stream is declared by its name.*%1: T[\r\n]"
	"x[t := in console" "" "sat T"
	NO_FAIL_REGEX)
# The T of the name reads as the true formula, so the parser stops behind it.
add_multiline_repl_test(refusal_advice-stream_with_a_T_in_its_name_without_its_step
	"the stream openTime is read at a step, as openTime[[]t[]].*%1: T[\r\n]"
	"openTime : sbf := out console" "sat G (openTime = 1)" "sat G (openTime[t] = 1)"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-arithmetic_without_a_type
	"has no arithmetic operations: write a type of numbers, as in `x:int[[]8[]]`.*%1: T[\r\n]"
	"sat ex x x + x = 0" "sat ex x:int[8] x + x = 0"
	NO_FAIL_REGEX REQUIRES bv)
add_multiline_repl_test(refusal_advice-arithmetic_without_a_type_overflow_off
	"has no arithmetic operations: write a type of numbers, as in `x:int[[]8[]]`.*%1: T[\r\n]"
	"overflow off" "sat ex x:sbf x + x = 0" "sat ex x:int[8] x + x = 0"
	NO_FAIL_REGEX REQUIRES bv)
add_multiline_repl_test(refusal_advice-floating_point_operation_without_a_type
	"isnan takes floating-point values, and its operand is of type tau: write its type, as in `isnan[(]x:f32[)]`.*%1: T[\r\n]"
	"sat ex x isnan(x)" "sat ex x isnan(x:f32)"
	NO_FAIL_REGEX REQUIRES bv)
add_multiline_repl_test(refusal_advice-floating_point_operation_on_a_whole_number
	"is of type int[[]8[]]: convert it, as in `sqrt[(][(]f32[)] x[)]`.*%1: T[\r\n]"
	"sat ex x:int[8] sqrt(x) = x" "sat ex x:int[8] sqrt((f32) x) = {1.0}:f32"
	NO_FAIL_REGEX REQUIRES bv)
add_multiline_repl_test(refusal_advice-two_widths
	"Two widths meet through a cast: `[(]bv[[]16[]][)]` before the narrower value keeps its number.*%1: T[\r\n]"
	"sat ex x:bv[8], y:bv[16] x = y" "sat ex x:bv[8], y:bv[16] (bv[16]) x = y"
	NO_FAIL_REGEX REQUIRES bv)
# One name with two types: no cast helps.
add_multiline_repl_test(refusal_advice-one_name_with_two_types
	"Incompatible type information in x, expected :bv[[]8[]], found :int[[]8[]]"
	"sat ex x (x:bv[8] = 0 && x:int[8] = 0)"
	FAIL_REGEX "cast" REQUIRES bv)
add_multiline_repl_test(refusal_advice-minus_before_a_value
	"the opposite of a value is written `neg[(]x[)]`, and a negative number of a signed type `[{]-5[}]`.*%1: T[\r\n]"
	"sat ex x:int[8], y:int[8] y = -x" "sat ex x:int[8], y:int[8] y = neg(x)"
	NO_FAIL_REGEX REQUIRES bv)
add_multiline_repl_test(refusal_advice-complement_written_before_the_value
	"the complement of a value is written `i1[[]t[]]'`, and `!` negates a formula.*%1: T[\r\n]"
	"sat G o1[t]:sbf = !i1[t]" "sat G o1[t]:sbf = i1[t]'"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-values_joined_by_a_double_or
	"compare it, as in `i2[[]t[]] = 1`, or join values by `[|]`.*%1: T[\r\n]"
	"sat G (o1[t]:sbf = i1[t] || i2[t])" "sat G (o1[t]:sbf = i1[t] | i2[t])"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-time_constraint_beside_a_formula
	"`[[]t = 0[]]` is a formula of its own: what holds then follows `->`, as in `G [(][[]t = 0[]] -> [.][.][.][)]`.*%1: T[\r\n]"
	"sat G [t = 0] o1[t]:sbf = 0" "sat G ([t = 0] -> o1[t]:sbf = 0)"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-choice_with_one_branch
	"`C [?] A : B` has two branches: with one alone it is written `C -> A`.*%1: T[\r\n]"
	"sat G (i1[t]:sbf = 0 ? o1[t]:sbf = 0)" "sat G (i1[t]:sbf = 0 -> o1[t]:sbf = 0)"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-choice_between_values
	"`C [?] A : B` chooses between formulas, not between values: write `[(]C [?] x = a : x = b[)]`.*%1: T[\r\n]"
	"sat G (i1[t]:sbf = 0 ? 1 : 0) = o1[t]"
	"sat G (i1[t]:sbf = 0 ? o1[t]:sbf = 1 : o1[t]:sbf = 0)"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-multiple_of_the_step
	"a step is a number, or `t` plus or minus a number, as in `x[[]t-1[]]`: no multiple of `t`"
	"sat G o1[2t]:sbf = 0"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-quantified_variables_with_a_full_stop
	"follows its variables without a `.`, as in `ex x, y [(][.][.][.][)]`.*%1: T[\r\n]"
	"sat ex x, y. x = y" "sat ex x, y (x = y)"
	NO_FAIL_REGEX)
# Taken, with a line that says what a read of it will be.
add_multiline_repl_test(refusal_advice-stream_named_as_an_operator_and_more
	"`Hot[[]t[]]` is read as `H ot[[]t[]]`, since an operator takes no space after it: give the stream a name.*%1: T[\r\n]"
	"Hot : sbf := out console" "heat : sbf := out console" "sat G heat[t] = 1"
	NO_FAIL_REGEX)
add_multiline_repl_test(refusal_advice-stream_named_as_an_operator_alone
	"%1: T[\r\n]"
	"Stop : sbf := out console" "G : sbf := out console" "sat Stop[0] = 1 && G[0] = 1"
	FAIL_REGEX "takes no space")
foreach(_head "neg(x)" "bits(x)" "round(x, y)" "min(x, y)")
	string(REGEX REPLACE "[(].*" "" _name "${_head}")
	string(REPLACE "(" "[(]" _shown "${_head}")
	string(REPLACE ")" "[)]" _shown "${_shown}")
	set(_read "a value, not a formula")
	if(_name STREQUAL "min")
		set(_read "the builtin operation")
	endif()
	add_multiline_repl_test(refusal_advice-predicate_named_as_the_operation_${_name}
		"`${_shown}` is read as ${_read}, so no call finds this definition: give it another name.*%1: T[\r\n]"
		"${_head} := x = 0" "is_zero(x) := x = 0" "sat is_zero(0)"
		NO_FAIL_REGEX)
endforeach()
add_multiline_repl_test(refusal_advice-function_named_as_an_operation
	"%1: T[\r\n]"
	"neg(x:sbf):sbf := x" "rem(x:bv[8], y:bv[8]):bv[8] := x" "min(x) := x = 0"
	"sat neg(0:sbf) = 0 && min(0) && rem({5}:bv[8], {2}:bv[8]) = {5}:bv[8]"
	FAIL_REGEX "no call finds")
add_multiline_repl_test(refusal_advice-function_named_as_max_of_two
	"`max[(]x[^`]*` is read as the builtin operation, so no call finds this definition.*%1: T[\r\n]"
	"max(x:bv[8], y:bv[8]):bv[8] := x" "left(x:bv[8], y:bv[8]):bv[8] := x"
	"sat left({1}:bv[8], {2}:bv[8]) = {1}:bv[8]"
	NO_FAIL_REGEX)
# Other arguments or an index: the calls find these, and nothing is said.
add_multiline_repl_test(refusal_advice-predicate_named_as_an_operation_and_found
	"%1: T[\r\n]"
	"neg(x:sbf, y:sbf) := x = y" "abs() := 1 = 1" "max[0](x:sbf, y:sbf) := x = y"
	"round[0](x:sbf) := x = 0"
	"sat neg(0:sbf, 0:sbf) && abs() && max[0](1:sbf, 1:sbf) && round[0](0:sbf)"
	FAIL_REGEX "no call finds")
