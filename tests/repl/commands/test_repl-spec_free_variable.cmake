# A specification is closed (README, "Variables and uninterpreted
# constants"): a free variable in it is refused with one error that names it,
# not read as a value the system may change at every step. `sat`, `unsat` and
# `valid` keep their verdict and say in a warning how they read free
# variables: existentially quantified from the outside for `sat` and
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

# sat, unsat and valid keep their verdict and warn.
add_repl_test(spec_free_variable-sat_warns
	"sat G(o1[t]:sbf = x) && F(o1[t]:sbf = 0) && F(o1[t]:sbf = 1)"
	"the free variable x is read as existentially quantified from the outside.*%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "Error|universally|${_tau_spec_fv_crash}" REQUIRES ltlsynt)
add_repl_test(spec_free_variable-unsat_warns
	"unsat x:sbf = 0 && y:sbf = 1"
	"the free variables x, y are read as existentially quantified from the outside.*%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "Error|universally|${_tau_spec_fv_crash}")
add_repl_test(spec_free_variable-valid_warns
	"valid x:sbf = 0"
	"the free variable x is read as universally quantified from the outside.*%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "Error|existentially|${_tau_spec_fv_crash}")
# No warning without a free variable (control).
add_repl_test(spec_free_variable-sat_closed_no_warning
	"sat (ex x (x:sbf = 0)) && o1[0]:sbf = <:c>:sbf"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "free variable|Error|${_tau_spec_fv_crash}")
