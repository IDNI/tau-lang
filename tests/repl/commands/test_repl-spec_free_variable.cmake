# A specification is closed (README, "Variables and uninterpreted
# constants"): a free variable in it is refused with one error that names it,
# not read as a value the system may change at every step. `sat`, `unsat` and
# `valid` read a free variable x as the uninterpreted constant <:x> and say
# so in a warning: existentially quantified from the outside for `sat` and
# `unsat`, universally for `valid`.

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

# sat, unsat and valid read a free variable x as the constant <:x> and warn.
add_repl_test(spec_free_variable-sat_warns
	"sat G(o1[t]:sbf = x) && F(o1[t]:sbf = 0) && F(o1[t]:sbf = 1)"
	"the free variable x is read as the uninterpreted constant <:x>, existentially quantified from the outside.*%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "Error|universally|${_tau_spec_fv_crash}" REQUIRES ltlsynt)
add_repl_test(spec_free_variable-unsat_warns
	"unsat x:sbf = 0 && y:sbf = 1"
	"the free variables x, y are read as the uninterpreted constants <:x>, <:y>, existentially quantified from the outside.*%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "Error|universally|${_tau_spec_fv_crash}")
add_repl_test(spec_free_variable-valid_warns
	"valid x:sbf = 0"
	"the free variable x is read as the uninterpreted constant <:x>, universally quantified from the outside.*%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "Error|existentially|${_tau_spec_fv_crash}")
# The verdict is the one of <:x>: one value for the whole trace. Devel
# answered T for sat, letting x take 0 at one step and 1 at another, and F
# for valid of the negation.
add_repl_test(spec_free_variable-sat_until_reads_one_constant
	"sat G(o1[t]:sbf = x) && (T U (o1[t]:sbf = 0)) && (T U (o1[t]:sbf = 1))"
	"the free variable x is read as the uninterpreted constant <:x>, existentially quantified from the outside.*%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "Error|%1: T|${_tau_spec_fv_crash}" REQUIRES ltlsynt)
add_repl_test(spec_free_variable-valid_until_reads_one_constant
	"valid !(G(o1[t]:sbf = x) && (T U (o1[t]:sbf = 0)) && (T U (o1[t]:sbf = 1)))"
	"the free variable x is read as the uninterpreted constant <:x>, universally quantified from the outside.*%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "Error|%1: F|${_tau_spec_fv_crash}" REQUIRES ltlsynt)
# The warning names what the check read: an argument that the definition
# drops is no longer in the formula decided, cannot change the answer, and is
# not named. The tip before named x.
add_repl_test(spec_free_variable-sat_dropped_argument_no_warning
	"p(k:sbf) := T. sat p(x:sbf)"
	"%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "free variable|Error|${_tau_spec_fv_crash}")
# Each variable read is named with the constant it is read as, and only
# those: x_1 is dropped by h, x is read as a constant apart from <:x> and
# from <:x_1>. The tip before named x and x_1, both as <:x_1>.
add_repl_test(spec_free_variable-sat_warning_names_what_is_read
	"h(k:sbf) := T. sat G(o[t]:sbf = <:x>:sbf && x:sbf != 0) && h(x_1:sbf)"
	"the free variable x is read as the uninterpreted constant <:x_[12]>, existentially quantified from the outside.*%1: T[\r\n]"
	FLAGS --charvar false NO_TRACE
	FAIL_REGEX "x, x_1|<:x>, |Error|%1: F|${_tau_spec_fv_crash}" REQUIRES ltlsynt)
# No warning without a free variable (control).
add_repl_test(spec_free_variable-sat_closed_no_warning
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
# A binder of the same name does not keep the free x from being one
# constant: only the free occurrences are replaced. The tip before answered
# sat T and valid F, x changing from step to step.
add_repl_test(spec_free_variable-sat_shadowed_name_reads_one_constant
	"sat G(o1[t]:sbf = x && (fex x:sbf x) = 1) && (T U (o1[t]:sbf = 0)) && (T U (o1[t]:sbf = 1))"
	"the free variable x is read as the uninterpreted constant <:x>, existentially quantified from the outside.*%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "Error|%1: T|${_tau_spec_fv_crash}" REQUIRES ltlsynt)
add_repl_test(spec_free_variable-valid_shadowed_name_reads_one_constant
	"valid !(G(o1[t]:sbf = x && (fex x:sbf x) = 1) && (T U (o1[t]:sbf = 0)) && (T U (o1[t]:sbf = 1)))"
	"the free variable x is read as the uninterpreted constant <:x>, universally quantified from the outside.*%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "Error|%1: F|${_tau_spec_fv_crash}" REQUIRES ltlsynt)
# The bound x keeps its own meaning: fex x x is 1 whatever the constant is,
# so the constant may be 0 (control; replacing the bound x too gives F).
add_repl_test(spec_free_variable-sat_shadowed_name_binder_kept
	"sat G(o1[t]:sbf = x && (fex x:sbf x) = 1) && G(o1[t]:sbf = 0)"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "Error|%1: F|${_tau_spec_fv_crash}" REQUIRES ltlsynt)
# With <:x> written, the free x is read as another constant, which no other
# free variable is read as, and the warning names the one chosen. The tip
# before read x and x_ as one constant <:x_> and answered F.
add_repl_test(spec_free_variable-sat_fresh_constants_stay_apart
	"sat G(o1[t]:sbf = <:x>:sbf && x:sbf != x_:sbf)"
	"the free variables x, x_ are read as the uninterpreted constants <:x_1>, <:x_>, existentially quantified from the outside.*%1: T[\r\n]"
	FLAGS --charvar false NO_TRACE
	FAIL_REGEX "Error|%1: F|${_tau_spec_fv_crash}" REQUIRES ltlsynt)
# A member of a namespaced tuple constant is no free variable either; devel
# answers T. The tip before reported ns:p.
add_multiline_repl_test(spec_free_variable-namespaced_tuple_constant_realizable
	"%[0-9]+: T[\r\n]"
	"type Point = {a: sbf, b: sbf}" "realizable <ns:p>:Point = 0"
	FAIL_REGEX "free variable|Error|${_tau_spec_fv_crash}")

# `bot:qint` without braces is the product of the free variables b, o and t,
# not the least element: the warning says how the element is written
add_repl_test(spec_free_variable-warning_names_braced_bot
	"valid {[0,1)}:qint & {[1,2)}:qint = bot:qint"
	"the least and the greatest element are written \\{bot\\}:T and \\{top\\}:T"
	NO_TRACE REQUIRES qint)
