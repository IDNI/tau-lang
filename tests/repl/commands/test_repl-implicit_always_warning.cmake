# A specification that reads a stream at the current step and has no future
# temporal operator is read as G (...) today. A coming change reads it at
# step 0 only, as TLSF and LTL do (README, "implicitly assumed to be a `G`"),
# so such a command warns once, and its answer stays the same.

set(_iaw_text "this specification has no future temporal operator: Tau reads it as G [(][.][.][.][)] today; a coming change will read it at step 0 only, as TLSF and LTL do; write G [(][.][.][.][)] to keep this meaning")
# a second warning, or an error, fails a case (`.` matches a newline too; an
# alternation such as (.|\n)* backtracks exponentially in CTest)
set(_iaw_once "no future temporal operator.*no future temporal operator|Error")
set(_iaw_none "no future temporal operator|Error")

# no temporal operator at all
add_repl_test(implicit_always_warning-sat_bare_stream
	"sat o1[t]:sbf = 0"
	"${_iaw_text}" FAIL_REGEX "${_iaw_once}" NO_TRACE)
# a past operator only
add_repl_test(implicit_always_warning-realizable_past_only
	"realizable H(o1[t]:sbf = 0)"
	"${_iaw_text}" FAIL_REGEX "${_iaw_once}" NO_TRACE)
add_repl_test(implicit_always_warning-run_bare_stream
	"run 2 steps o1[t]:sbf = 0"
	"${_iaw_text}" FAIL_REGEX "${_iaw_once}" NO_TRACE)

# Controls, which devel passes too: a future operator, or no stream read at
# the current step, gives no warning, and the answer is the same.
add_repl_test(implicit_always_warning-always_is_silent
	"realizable G(o1[t]:sbf = 0)"
	"%1: T[\r\n]" FAIL_REGEX "${_iaw_none}" NO_TRACE)
add_repl_test(implicit_always_warning-sometimes_is_silent
	"sat F(o1[t]:sbf = 1)"
	"%1: T[\r\n]" FAIL_REGEX "${_iaw_none}" NO_TRACE)
add_repl_test(implicit_always_warning-boolean_formula_is_silent
	"sat x = 0"
	"%1: T[\r\n]" FAIL_REGEX "${_iaw_none}" NO_TRACE)
# TLSF INVARIANTS import under always: the circuit comes without the warning
add_raw_repl_test(implicit_always_warning-tlsf_invariants_are_silent
	"d=$(mktemp -d) && printf 'INFO { SEMANTICS: Mealy TARGET: Mealy }\\nMAIN { INPUTS { r; } OUTPUTS { g; } INVARIANTS { g <-> r; } }\\n' > $d/s.tlsf && ${TAU_RUN} import-tlsf $d/s.tlsf -o $d/s.tau && ${TAU_RUN} gen --aiger $d/s.tau && head -1 $d/s.aag; r=$?; rm -rf $d; exit $r"
	"\naag [0-9]+ [0-9]+ [0-9]+ [0-9]+ [0-9]+\n" FAIL_REGEX "${_iaw_none}"
	REQUIRES hostfs bv ltlsynt)
