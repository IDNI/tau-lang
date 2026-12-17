# A top-level conjunct with no future temporal operator is read as G (...)
# today, also beside a temporal one (README, "implicitly assumed to be a
# `G`"). A coming change reads a specification at step 0 only, as TLSF and LTL
# do, so a command warns once about the conjuncts so read that read a stream
# at the current step, naming them, and its answer stays the same.

set(_iaw_g "G [(][.][.][.][)]")
set(_iaw_one "a conjunct with no future temporal operator: Tau reads it as ${_iaw_g} today; a coming change will read it at step 0 only, as TLSF and LTL do; write ${_iaw_g} around it to keep this meaning")
set(_iaw_many "conjuncts with no future temporal operator: Tau reads each as ${_iaw_g} today; a coming change will read them at step 0 only, as TLSF and LTL do; write ${_iaw_g} around each to keep this meaning")
# a second warning, or an error, fails a case (`.` matches a newline too; an
# alternation such as (.|\n)* backtracks exponentially in CTest)
set(_iaw_once "no future temporal operator.*no future temporal operator|Error")
set(_iaw_none "no future temporal operator|Error")

# no temporal operator at all
add_repl_test(implicit_always_warning-sat_bare_stream
	"sat o1[t]:sbf = 0"
	"${_iaw_one} [(]value=o1\\[t\\]:sbf = 0[)]\n.*%1: T[\r\n]"
	FAIL_REGEX "${_iaw_once}" NO_TRACE)
# a past operator only
add_repl_test(implicit_always_warning-realizable_past_only
	"realizable H(o1[t]:sbf = 0)"
	"${_iaw_one} [(]value=[^\n]*o1\\[t\\]:sbf = 0[^\n]*[)]\n.*%1: T[\r\n]"
	FAIL_REGEX "${_iaw_once}" NO_TRACE REQUIRES ltlsynt)
add_repl_test(implicit_always_warning-run_bare_stream
	"run 2 steps o1[t]:sbf = 0"
	"${_iaw_one} [(]value=o1\\[t\\]:sbf = 0[)]"
	FAIL_REGEX "${_iaw_once}" NO_TRACE)

# A bare conjunct beside a future operator is read as always too, and is
# named: o1 is 1 at every step, so it is never 0 (devel answers T for
# o1[0]:sbf = 1 && F(o1[t]:sbf = 0), the reading at step 0).
add_repl_test(implicit_always_warning-sat_bare_conjunct_beside_sometimes
	"sat o1[t]:sbf = 1 && F(o1[t]:sbf = 0)"
	"${_iaw_one} [(]value=o1\\[t\\]:sbf = 1[)]\n.*%1: F[\r\n]"
	FAIL_REGEX "${_iaw_once}" NO_TRACE)
add_repl_test(implicit_always_warning-realizable_bare_conjunct_beside_sometimes
	"realizable o2[t]:sbf = i1[t]:sbf && F(o1[t]:sbf = 1)"
	"${_iaw_one} [(]value=o2\\[t\\]:sbf = i1\\[t\\]:sbf[)]\n.*%1: T[\r\n]"
	FAIL_REGEX "${_iaw_once}" NO_TRACE REQUIRES ltlsynt)

# A core is found by deciding subsets of the conjuncts again, and explain
# decides the core once more: each command still warns once.
add_repl_test(implicit_always_warning-unrealizable_core_warns_once
	"unrealizable_core o1[t]:sbf = 0 && o1[t]:sbf = 1"
	"${_iaw_many} [(]value=o1\\[t\\]:sbf = 0; o1\\[t\\]:sbf = 1[)]"
	FAIL_REGEX "${_iaw_once}" NO_TRACE)
add_repl_test(implicit_always_warning-explain_warns_once
	"explain o1[t]:sbf = 0 && o1[t]:sbf = 1"
	"${_iaw_many} [(]value=o1\\[t\\]:sbf = 0; o1\\[t\\]:sbf = 1[)]"
	FAIL_REGEX "${_iaw_once}" NO_TRACE)

# An update is read like a specification: the run warns once, when it reads
# the update o2[t] = 1, and o2 is 1 from the next step on.
add_multiline_repl_test(implicit_always_warning-run_update_warns
	"u\\[0\\] *:= [^\n]*\n.*${_iaw_one} [(]value=o2\\[t\\]:sbf = 1[)]\n.*o2\\[1\\] := 1"
	STDIN "disable benchmarks\\nrun 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0).\\no2[t]:sbf = 1.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${_iaw_once}")

# A rule of type tau on an input that is no update is a value: no warning,
# at no step.
add_multiline_repl_test(implicit_always_warning-run_input_rule_is_silent
	"o1\\[0\\] *:= [^\n]*o2\\[t\\]:sbf[^\n]*\n.*o1\\[2\\] *:= "
	STDIN "disable benchmarks\\nrun 3 steps G(o1[t] = i1[t]).\\no2[t]:sbf = 1.\\no2[t]:sbf = 1.\\no2[t]:sbf = 1.\\nq\\nq\\n"
	FAIL_REGEX "${_iaw_none}")

# A specification file warns when it runs, and gen when it generates the
# program; a call of a definition without a future operator is a bare
# conjunct, and one of a definition written with G is not.
add_raw_repl_test(implicit_always_warning-spec_file_warns
	"d=$(mktemp -d) && printf 'o1 : sbf := out console.\\no1[t] = 0.\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; r=$?; rm -rf $d; exit $r"
	"${_iaw_one} [(]value=o1\\[t\\]:sbf = 0[)]"
	FAIL_REGEX "${_iaw_once}" REQUIRES hostfs)
add_raw_repl_test(implicit_always_warning-gen_warns
	"d=$(mktemp -d) && printf 'o1 : sbf := out console.\\no1[t] = 0.\\n' > $d/s.tau && ${TAU_RUN} gen $d/s.tau -o $d/out; r=$?; rm -rf $d; exit $r"
	"${_iaw_one} [(]value=o1\\[t\\]:sbf = 0[)]"
	FAIL_REGEX "${_iaw_once}" REQUIRES hostfs)
add_raw_repl_test(implicit_always_warning-spec_file_bare_definition_warns
	"d=$(mktemp -d) && printf 'q(x:sbf) := x = 0.\\no1 : sbf := out console.\\nq(o1[t]).\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; r=$?; rm -rf $d; exit $r"
	"${_iaw_one} [(]value=q[(]o1\\[t\\]:sbf[)][)]"
	FAIL_REGEX "${_iaw_once}" REQUIRES hostfs)

# Controls, which devel passes too: a future operator, also in a called
# definition, no stream, or streams at fixed positions only, give no warning,
# and the answer is the same.
add_repl_test(implicit_always_warning-always_is_silent
	"realizable G(o1[t]:sbf = 0)"
	"%1: T[\r\n]" FAIL_REGEX "${_iaw_none}" NO_TRACE)
add_repl_test(implicit_always_warning-sometimes_is_silent
	"sat F(o1[t]:sbf = 1)"
	"%1: T[\r\n]" FAIL_REGEX "${_iaw_none}" NO_TRACE)
add_repl_test(implicit_always_warning-boolean_formula_is_silent
	"sat x = 0"
	"%1: T[\r\n]" FAIL_REGEX "${_iaw_none}" NO_TRACE)
add_repl_test(implicit_always_warning-fixed_position_is_silent
	"sat o1[0]:sbf = 0"
	"%1: T[\r\n]" FAIL_REGEX "${_iaw_none}" NO_TRACE)
add_raw_repl_test(implicit_always_warning-spec_file_always_definition_is_silent
	"d=$(mktemp -d) && printf 'p(x:sbf) := G(x = 0).\\no1 : sbf := out console.\\np(o1[t]).\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; r=$?; rm -rf $d; exit $r"
	"o1\\[0\\] := 0" FAIL_REGEX "${_iaw_none}" REQUIRES hostfs)
# TLSF INVARIANTS import under always: the circuit comes without the warning
add_raw_repl_test(implicit_always_warning-tlsf_invariants_are_silent
	"d=$(mktemp -d) && printf 'INFO { SEMANTICS: Mealy TARGET: Mealy }\\nMAIN { INPUTS { r; } OUTPUTS { g; } INVARIANTS { g <-> r; } }\\n' > $d/s.tlsf && ${TAU_RUN} import-tlsf $d/s.tlsf -o $d/s.tau && ${TAU_RUN} gen --aiger $d/s.tau && head -1 $d/s.aag; r=$?; rm -rf $d; exit $r"
	"\naag [0-9]+ [0-9]+ [0-9]+ [0-9]+ [0-9]+\n" FAIL_REGEX "${_iaw_none}"
	REQUIRES hostfs bv ltlsynt)
