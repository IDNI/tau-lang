# A specification is closed (README, "Variables and uninterpreted
# constants"): a free variable in it is refused with one error that names it,
# not read as a value the system may change at every step. `sat`, `unsat` and
# `valid` refuse one as well: the variable is quantified, or written as the
# uninterpreted constant <:x>.

include(add_repl_test)

set(_tau_spec_fv_crash "Assertion|Segmentation|terminate called|Aborted")
set(_tau_spec_fv_x "x is a free variable\\. A specification cannot have one: write <:x> for an uninterpreted constant, or bind x with a quantifier\\.")

# Refused: devel answered T, x changing from step to step.
add_repl_test(spec_free_variable-realizable_refused
	"realizable G(o1[t]:sbf = x) && F(o1[t]:sbf = 0) && F(o1[t]:sbf = 1)"
	"${_tau_spec_fv_x}" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
# Two free variables are named in one error.
add_repl_test(spec_free_variable-unrealizable_refused_names_both
	"unrealizable G (o1[t]:sbf = x && o2[t]:sbf = y)"
	"x, y are free variables\\. A specification cannot have them: write <:x>, <:y> for uninterpreted constants, or bind x, y with quantifiers\\."
	NO_TRACE FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
# A definition's parameter is not free in its body; a variable of the body
# that is no parameter is.
add_repl_test(spec_free_variable-realizable_definition_body
	"p(y) := y = x. realizable G (p(o1[t]))"
	"${_tau_spec_fv_x}" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|y is a free|${_tau_spec_fv_crash}")
add_repl_test(spec_free_variable-unrealizable_core_refused
	"unrealizable_core G (o1[t]:sbf = x && o1[t]:sbf != x)"
	"${_tau_spec_fv_x}" NO_TRACE
	FAIL_REGEX "%[0-9]+:|${_tau_spec_fv_crash}")
add_repl_test(spec_free_variable-run_refused
	"run G (o1[t]:sbf = x)"
	"${_tau_spec_fv_x}" NO_TRACE
	FAIL_REGEX "o1\\[0\\] *:=|${_tau_spec_fv_crash}")
# A spec file run by `tau <file>` is refused the same way, with exit status 1.
add_raw_repl_test(spec_free_variable-spec_file_refused
	"d=$(mktemp -d) && printf 'G (o1[t]:sbf = x).\\n' > $d/s.tau && out=$(${TAU_RUN} $d/s.tau -q 2>&1 < /dev/null); r=$?; rm -rf $d; echo \"exit=$r $out\""
	"exit=1 .*${_tau_spec_fv_x}"
	FAIL_REGEX "o1\\[0\\] *:=|${_tau_spec_fv_crash}" REQUIRES hostfs)

# Not refused: an uninterpreted constant, a bound variable, a fixed-time read
# of a stream, and a definition's parameter (controls: devel answers alike).
add_repl_test(spec_free_variable-uconst_realizable
	"realizable G(o1[t]:sbf = <:x>:sbf) && F(o1[t]:sbf = 0) && F(o1[t]:sbf = 1)"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "free variable|Error|${_tau_spec_fv_crash}" REQUIRES ltlsynt)
add_repl_test(spec_free_variable-bound_realizable
	"realizable G(ex x (o1[t]:sbf = x)) && F(o1[t]:sbf = 0) && F(o1[t]:sbf = 1)"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "free variable|Error|${_tau_spec_fv_crash}" REQUIRES ltlsynt)
add_repl_test(spec_free_variable-fixed_time_read_realizable
	"realizable G(o1[t]:sbf = i1[0]:sbf)"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "free variable|Error|${_tau_spec_fv_crash}" REQUIRES ltlsynt)
add_repl_test(spec_free_variable-definition_parameter_realizable
	"p(y) := y = 0. realizable G (p(o1[t]))"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "free variable|Error|${_tau_spec_fv_crash}")

# Folding and expansion do not hide a free variable: it is looked for as
# written. The tip before this check answered T for the first and named only
# y in the second.
add_repl_test(spec_free_variable-realizable_folded_equality
	"realizable x:sbf = x:sbf"
	"${_tau_spec_fv_x}" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
add_repl_test(spec_free_variable-realizable_folded_equality_and_another
	"realizable x:sbf = x:sbf && y:sbf = 0"
	"x, y are free variables\\. A specification cannot have them: write <:x>, <:y> for uninterpreted constants, or bind x, y with quantifiers\\."
	NO_TRACE FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
# An argument the definition does not use is still written.
add_repl_test(spec_free_variable-realizable_unused_argument
	"p(k:sbf) := T. realizable p(x:sbf)"
	"${_tau_spec_fv_x}" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|k is a free|${_tau_spec_fv_crash}")
# A tau constant is a specification: its free variables are named.
add_repl_test(spec_free_variable-nested_tau_constant
	"realizable G (o1[t]:tau = { o2[t]:sbf = x:sbf }:tau)"
	"a Tau formula constant must be closed: ${_tau_spec_fv_x}" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
# A member of a tuple constant is no free variable; a tuple variable is one,
# named as written.
add_multiline_repl_test(spec_free_variable-tuple_constant_realizable
	"%[0-9]+: T[\r\n]"
	"type Point = {a: sbf, b: sbf}" "realizable <:p>:Point = 0"
	FAIL_REGEX "free variable|Error|${_tau_spec_fv_crash}")
add_multiline_repl_test(spec_free_variable-tuple_variable_refused
	"${_tau_spec_fv_x}"
	"type Point = {a: sbf, b: sbf}" "realizable x:Point = 0"
	FAIL_REGEX "<:x\\.a>|x\\.a, x\\.b|%[0-9]+: [TF]|${_tau_spec_fv_crash}")

# sat, unsat and valid name it too and say what to write. Before, they read x
# as <:x>, for some value or for every value, with a warning.
set(_tau_fm_fv_x "x is a free variable: quantify it, as in `ex x [.][.][.]` or `all x [.][.][.]`, or write <:x> for an uninterpreted constant[.]")
add_repl_test(spec_free_variable-sat_refused
	"sat x:sbf = 0" "${_tau_fm_fv_x}" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
# Over time a quantifier in front is decided for finite types only, so the
# constant comes first.
add_repl_test(spec_free_variable-sat_over_time_refused
	"sat G(o1[t]:sbf = x) && F(o1[t]:sbf = 0) && F(o1[t]:sbf = 1)"
	"x is a free variable: write <:x> for an uninterpreted constant, which has one value for the whole trace, or quantify it inside the temporal operator, as in `always [(]ex x [.][.][.][)]`[.]"
	NO_TRACE FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
add_repl_test(spec_free_variable-valid_until_refused_names_both
	"valid (x:sbf = 0) U (y:sbf = 0)"
	"x, y are free variables: write <:x>, <:y> for uninterpreted constants, which have one value for the whole trace, or quantify them inside the temporal operator"
	NO_TRACE FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
add_repl_test(spec_free_variable-unsat_refused_names_both
	"unsat x:sbf = 0 && y:sbf = 1"
	"x, y are free variables: quantify them, as in `ex x, y [.][.][.]` or `all x, y [.][.][.]`, or write <:x>, <:y> for uninterpreted constants[.]"
	NO_TRACE FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
add_repl_test(spec_free_variable-valid_refused
	"valid x:sbf = 0" "${_tau_fm_fv_x}" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
# What the message says to write: a constant has one value for the whole
# trace, some value for sat and any value for valid.
add_repl_test(spec_free_variable-sat_until_reads_one_constant
	"sat G(o1[t]:sbf = <:x>:sbf) && (T U (o1[t]:sbf = 0)) && (T U (o1[t]:sbf = 1))"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "free variable|Error|%1: T|${_tau_spec_fv_crash}" REQUIRES ltlsynt)
add_repl_test(spec_free_variable-valid_until_reads_one_constant
	"valid !(G(o1[t]:sbf = <:x>:sbf) && (T U (o1[t]:sbf = 0)) && (T U (o1[t]:sbf = 1)))"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "free variable|Error|%1: F|${_tau_spec_fv_crash}" REQUIRES ltlsynt)
# Written is free, also where simplification or a definition drops it, and
# where a binder of the same name binds other occurrences.
add_repl_test(spec_free_variable-valid_folded_equality_refused
	"valid x:sbf = x:sbf" "${_tau_fm_fv_x}" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
add_repl_test(spec_free_variable-sat_dropped_argument_refused
	"p(k:sbf) := T. sat p(x:sbf)" "${_tau_fm_fv_x}" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|k is a free|${_tau_spec_fv_crash}")
add_repl_test(spec_free_variable-sat_definition_body_refused
	"p(y) := y = x. sat p(0)" "${_tau_fm_fv_x}" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|y is a free|${_tau_spec_fv_crash}")
add_repl_test(spec_free_variable-sat_shadowed_name_refused
	"sat x:sbf = 0 && (ex x x:sbf = 1)" "${_tau_fm_fv_x}" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
# A history entry is checked like the text it stands for. No quantifier around the entry
# binds its x, so the message says what does.
add_repl_test(spec_free_variable-sat_history_refused
	"x:sbf = 0. sat %1" "x is a free variable of %1, and a quantifier written around %1 does not bind it" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
add_repl_test(spec_free_variable-sat_quantified_free_function
	"sat ex f:bf<sbf>[1->1] f(x) = 0" "${_tau_fm_fv_x}" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
# solve is asked for the values of free variables, and n keeps them.
add_repl_test(spec_free_variable-solve_takes_a_free_variable
	"solve x:sbf = 0" "x := [{] 0 [}]:sbf" NO_TRACE
	FAIL_REGEX "free variable|Error|${_tau_spec_fv_crash}")
# The time given to a definition that reads a stream at it is no variable;
# any other t is one. realizable refused the first two before.
add_repl_test(spec_free_variable-time_argument_realizable
	"p(t) := o2[t]:sbf = 0. realizable G (o1[t]:sbf = 1 && p(t))"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "free variable|Error|${_tau_spec_fv_crash}")
add_repl_test(spec_free_variable-time_argument_sat
	"p(t) := o2[t]:sbf = 0. sat G (o1[t]:sbf = 1 && p(t))"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "free variable|Error|${_tau_spec_fv_crash}")
add_repl_test(spec_free_variable-t_as_a_value_refused
	"q(k:sbf) := k = 0. sat G (o1[t]:sbf = 1 && q(t))"
	"The time t cannot be an argument of a definition" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
# Nothing free (control).
add_repl_test(spec_free_variable-sat_closed
	"sat (ex x (x:sbf = 0)) && o1[0]:sbf = <:c>:sbf"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "free variable|Error|${_tau_spec_fv_crash}")

# A `{ }` constant of type tau is folded when it is parsed: `x = x` folds
# to T and x is gone. A free variable that simplification removes cannot
# change the answer and is not reported (by design).
add_repl_test(spec_free_variable-folded_tau_constant_folds_away
	"realizable G (o9[t]:tau = {x:sbf = x:sbf}:tau)"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "free variable|must be closed|Error|${_tau_spec_fv_crash}")
# Nested constants are parsed once per level: twenty levels answer at once.
# The tip before parsed each level's text twice, doubling the parses per
# level (twelve levels took 21 s, twenty would take hours).
set(_tau_spec_fv_nested "{T}:tau")
foreach(_tau_spec_fv_i RANGE 1 20)
	set(_tau_spec_fv_nested "{${_tau_spec_fv_nested} = 1:tau}:tau")
endforeach()
add_repl_test(spec_free_variable-nested_tau_constants_parse_once
	"n ${_tau_spec_fv_nested}"
	"%1: 1[\r\n]" NO_TRACE TIMEOUT 60
	FAIL_REGEX "Error|${_tau_spec_fv_crash}")
# Control: a constant of the constant is no free variable.
add_repl_test(spec_free_variable-folded_tau_constant_uconst
	"realizable G (o9[t]:tau = {<:x>:sbf = <:x>:sbf}:tau)"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "free variable|must be closed|Error|${_tau_spec_fv_crash}")
# A call reaches the definition of its arity only: the overload with two
# arguments is not called, and its z is not reported. The tip before named z.
add_repl_test(spec_free_variable-overload_of_other_arity
	"p(k:sbf) := T. p(k:sbf, j:sbf) := z:sbf = 0. realizable p(0:sbf)"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "free variable|Error|${_tau_spec_fv_crash}")
# The overload that is called is read (control).
add_repl_test(spec_free_variable-overload_called
	"p(k:sbf) := T. p(k:sbf, j:sbf) := z:sbf = 0. realizable p(0:sbf, 1:sbf)"
	"z is a free variable\\. A specification cannot have one" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
# A member of a namespaced tuple constant is no free variable either; devel
# answers T. The tip before reported ns:p.
add_multiline_repl_test(spec_free_variable-namespaced_tuple_constant_realizable
	"%[0-9]+: T[\r\n]"
	"type Point = {a: sbf, b: sbf}" "realizable <ns:p>:Point = 0"
	FAIL_REGEX "free variable|Error|${_tau_spec_fv_crash}")

# `bot:qint` without braces is the product of the free variables b, o and t,
# not the least element: the refusal says how the element is written
add_repl_test(spec_free_variable-warning_names_braced_bot
	"valid {[0,1)}:qint & {[1,2)}:qint = bot:qint"
	"the least and the greatest element are written \\{bot\\}:T and \\{top\\}:T"
	NO_TRACE REQUIRES qint)
