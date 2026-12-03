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
	"unrealizable o1[t]:sbf = x && o2[t]:sbf = y"
	"x, y are free variables\\. A specification cannot have them: write <:x>, <:y> for uninterpreted constants, or bind x, y with quantifiers\\."
	NO_TRACE FAIL_REGEX "%[0-9]+: [TF]|${_tau_spec_fv_crash}")
# A definition's parameter is not free in its body; a variable of the body
# that is no parameter is.
add_repl_test(spec_free_variable-realizable_definition_body
	"p(y) := y = x. realizable p(o1[t])"
	"${_tau_spec_fv_x}" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|y is a free|${_tau_spec_fv_crash}")
add_repl_test(spec_free_variable-unrealizable_core_refused
	"unrealizable_core o1[t]:sbf = x && o1[t]:sbf != x"
	"${_tau_spec_fv_x}" NO_TRACE
	FAIL_REGEX "o1\\[t\\]:sbf != x|${_tau_spec_fv_crash}")
add_repl_test(spec_free_variable-run_refused
	"run o1[t]:sbf = x"
	"${_tau_spec_fv_x}" NO_TRACE
	FAIL_REGEX "o1\\[0\\] *:=|${_tau_spec_fv_crash}")
# A spec file run by `tau <file>` is refused the same way, with exit status 1.
add_raw_repl_test(spec_free_variable-spec_file_refused
	"d=$(mktemp -d) && printf 'o1[t]:sbf = x.\\n' > $d/s.tau && out=$(${TAU_RUN} $d/s.tau -q 2>&1 < /dev/null); r=$?; rm -rf $d; echo \"exit=$r $out\""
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
	"p(y) := y = 0. realizable p(o1[t])"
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
	"realizable o1[t]:tau = { o2[t]:sbf = x:sbf }:tau"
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
# A definition's unused argument is still written: the warning names it.
add_repl_test(spec_free_variable-sat_unused_argument_warns
	"p(k:sbf) := T. sat p(x:sbf)"
	"the free variable x is read as the uninterpreted constant <:x>, existentially quantified from the outside.*%[0-9]+: T[\r\n]"
	NO_TRACE FAIL_REGEX "Error|k is|${_tau_spec_fv_crash}")
# No warning without a free variable (control).
add_repl_test(spec_free_variable-sat_closed_no_warning
	"sat (ex x (x:sbf = 0)) && o1[0]:sbf = <:c>:sbf"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "free variable|Error|${_tau_spec_fv_crash}")
