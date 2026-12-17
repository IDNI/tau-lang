# Time in a specification must be bound before any rewrite or decision.
set(_open "too open[.] Time t occurs outside a temporal operator[.] Write G [(][.][.][.][)] around the formula or use an absolute step")
set(_answer "no future temporal operator|%[0-9]+: [TF]|o1\\[0\\] *:=")
add_repl_test(free_time-sat_bare_stream
	"sat o1[t]:sbf = 0"
	"${_open}" FAIL_REGEX "${_answer}" NO_TRACE)
add_repl_test(free_time-valid_negated_atom
	"valid !(o1[t]:sbf = 0)"
	"${_open}" FAIL_REGEX "${_answer}" NO_TRACE)
add_repl_test(free_time-unsat_folded_operand
	"unsat T || (o1[t]:sbf = 0)"
	"${_open}" FAIL_REGEX "${_answer}" NO_TRACE)
add_repl_test(free_time-time_constraint
	"sat [t > 2]"
	"${_open}" FAIL_REGEX "${_answer}" NO_TRACE)
add_repl_test(free_time-run_forward_as_written
	"run 2 steps (o1[t+1]:sbf = o2[t]:sbf)"
	"${_open} [(]value=o1\\[t[+]1\\]" FAIL_REGEX "${_answer}" NO_TRACE)
add_repl_test(free_time-sat_bare_conjunct_beside_sometimes
	"sat o1[t]:sbf = 1 && F(o1[t]:sbf = 0)"
	"${_open}" FAIL_REGEX "${_answer}" NO_TRACE)
add_repl_test(free_time-realizable_shared_operand
	"realizable (o1[t]:sbf = 0) && G(o1[t]:sbf = 0)"
	"${_open}" FAIL_REGEX "${_answer}" NO_TRACE)
add_repl_test(free_time-unrealizable_core
	"unrealizable_core o1[t]:sbf = 0 && o1[t]:sbf = 1"
	"${_open}" FAIL_REGEX "${_answer}" NO_TRACE)
add_repl_test(free_time-explain
	"explain o1[t]:sbf = 0 && o1[t]:sbf = 1"
	"${_open}" FAIL_REGEX "${_answer}" NO_TRACE)

# The error must precede the first output or the creation of an artifact.
add_raw_repl_test(free_time-spec_file
	"d=$(mktemp -d) && printf 'o1 : sbf := out console.\\no1[t] = 0.\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; echo exit=$?; rm -rf $d"
	"${_open}" FAIL_REGEX "${_answer}|exit=0" REQUIRES hostfs)
add_raw_repl_test(free_time-gen
	"d=$(mktemp -d) && printf 'o1 : sbf := out console.\\no1[t] = 0.\\n' > $d/s.tau && ${TAU_RUN} gen $d/s.tau -o $d/out; echo exit=$?; test ! -e $d/out || echo generated; rm -rf $d"
	"${_open}" FAIL_REGEX "${_answer}|exit=0|generated" REQUIRES hostfs)
add_raw_repl_test(free_time-aiger
	"d=$(mktemp -d) && printf 'o1[t-1]:bv[1] = 0.\\n' > $d/s.tau && ${TAU_RUN} gen --aiger $d/s.tau -o $d/c.aag; echo exit=$?; test ! -e $d/c.aag || echo generated; rm -rf $d"
	"${_open}" FAIL_REGEX "${_answer}|exit=0|generated" REQUIRES hostfs bv)
add_raw_repl_test(free_time-bare_argument
	"d=$(mktemp -d) && printf 'q(x:sbf) := x = 0.\\no1 : sbf := out console.\\nq(o1[t]).\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; echo exit=$?; rm -rf $d"
	"${_open}" FAIL_REGEX "${_answer}|exit=0" REQUIRES hostfs)
add_raw_repl_test(free_time-bare_body
	"d=$(mktemp -d) && printf 'q(x:sbf) := o1[t]:sbf = x.\\no1 : sbf := out console.\\nq(0:sbf).\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; echo exit=$?; rm -rf $d"
	"${_open}" FAIL_REGEX "${_answer}|exit=0" REQUIRES hostfs)
add_raw_repl_test(free_time-bound_at_call_site
	"d=$(mktemp -d) && printf 'q(x:sbf) := o1[t]:sbf = x.\\no1 : sbf := out console.\\nG (q(0:sbf)).\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; r=$?; rm -rf $d; exit $r"
	"o1\\[0\\] := 0" FAIL_REGEX "too open|Error" REQUIRES hostfs)

set(_iaw_g "G [(][.][.][.][)]")
set(_iaw_one "a conjunct with no future temporal operator: Tau reads it as ${_iaw_g} today; a coming change will read it at step 0 only, as TLSF and LTL do; write ${_iaw_g} around it to keep this meaning")
set(_iaw_once "no future temporal operator.*no future temporal operator|Error")
set(_iaw_none "no future temporal operator|Error")

# a past operator only
add_repl_test(implicit_always_warning-realizable_past_only
	"realizable H(o1[t]:sbf = 0)"
	"${_iaw_one} [(]value=[^\n]*o1\\[t\\]:sbf = 0[^\n]*[)]\n.*%1: T[\r\n]"
	FAIL_REGEX "${_iaw_once}" NO_TRACE REQUIRES ltlsynt)

# An update is a specification: the update o2[t] = 1 the run reads from u is
# too open, as api::update finds it. It is not performed, and the run goes on
# under its specification: o2 never gets a value, and o1 has one at step 2.
add_multiline_repl_test(implicit_always_warning-run_update_free_t_refused
	"u\\[0\\] *:= [^\n]*\n.*${_open}.*o1\\[2\\] := 0"
	STDIN "disable benchmarks\\nrun 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0).\\no2[t]:sbf = 1.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "o2\\[[0-9]\\] := |Updated specification|no future temporal operator|Error")
# Control: the same update under always is performed, and o2 is 1 from the
# next step on.
add_multiline_repl_test(implicit_always_warning-run_update_under_always_applies
	"Updated specification.*o2\\[1\\] := 1"
	STDIN "disable benchmarks\\nrun 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0).\\nG(o2[t]:sbf = 1).\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "too open|no future temporal operator|Error")
# Control: a rule with a free t on another input of the step is a value, not
# the update: the update under always that u carries beside it is performed.
add_multiline_repl_test(implicit_always_warning-run_update_beside_open_value_applies
	"Updated specification.*o2\\[1\\] := 1"
	STDIN "disable benchmarks\\nrun 3 steps G(u[t] = i1[t] && o5[t]:tau = i2[t]:tau) && G(o1[t]:sbf = 0).\\nG(o2[t]:sbf = 1).\\no9[t]:sbf = 1.\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "too open|Error")
# The same when that rule names only streams the update names: i2 does not
# flow into u, so its rule is a value, neither refused nor warned about.
add_multiline_repl_test(implicit_always_warning-run_update_beside_open_value_on_its_streams_applies
	"Updated specification.*o2\\[1\\] := 1"
	STDIN "disable benchmarks\\nrun 3 steps G(u[t] = i1[t] && o5[t]:tau = i2[t]:tau) && G(o1[t]:sbf = 0).\\nG(o2[t]:sbf = 1).\\no2[t]:sbf = 0.\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "too open|no future temporal operator|Error")
# A free t is refused as written, also where the update u carries no longer
# names the stream it stood on (o3 folds away).
add_multiline_repl_test(implicit_always_warning-run_update_free_t_folded_away_refused
	"u\\[0\\] *:= [^\n]*\n.*${_open}.*o1\\[2\\] := 0"
	STDIN "disable benchmarks\\nrun 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0).\\no2[t]:sbf = 1 && (o3[t]:sbf = 0 || o3[t]:sbf != 0).\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "o2\\[[0-9]\\] := |Updated specification|no future temporal operator|Error")
# An update u reads a step after its input came, u[t] = i1[t-1], is checked
# at the step u read it from: the update under always i1 carries at step 0
# is performed at step 1, beside the free t i1 carries at step 1, and that
# free t is refused at step 2, where u reads it: o3 is never written.
add_multiline_repl_test(implicit_always_warning-run_update_lookback_refused_where_read
	"Updated specification.*o2\\[2\\] := 1.*${_open}"
	STDIN "disable benchmarks\\nrun 4 steps G([t > 0] -> u[t] = i1[t-1]) && G(o1[t]:sbf = 0).\\nG(o2[t]:sbf = 1).\\no3[t]:sbf = 0.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "o3\\[[0-9]\\] := |no future temporal operator|Error")
# The same where the value reaches u through an output a step later.
add_multiline_repl_test(implicit_always_warning-run_update_through_output_refused_where_read
	"Updated specification.*o4\\[2\\] := 1.*${_open}"
	STDIN "disable benchmarks\\nrun 4 steps G(o2[t] = i1[t] && ([t > 0] -> u[t] = o2[t-1])) && G(o1[t]:sbf = 0).\\nG(o4[t]:sbf = 1).\\no3[t]:sbf = 0.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "o3\\[[0-9]\\] := |no future temporal operator|Error")
# Control: with no free t at any step, the update u reads a step after its
# input came is performed, and o2 is 1 from the step after on.
add_multiline_repl_test(implicit_always_warning-run_update_lookback_under_always_applies
	"Updated specification.*o2\\[2\\] := 1"
	STDIN "disable benchmarks\\nrun 4 steps G([t > 0] -> u[t] = i1[t-1]) && G(o1[t]:sbf = 0).\\nG(o2[t]:sbf = 1).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "too open|no future temporal operator|Error")

# A rule of type tau on an input that is no update is a value: no warning,
# at no step.
add_multiline_repl_test(implicit_always_warning-run_input_rule_is_silent
	"o1\\[0\\] *:= [^\n]*o2\\[t\\]:sbf[^\n]*\n.*o1\\[2\\] *:= "
	STDIN "disable benchmarks\\nrun 3 steps G(o1[t] = i1[t]).\\no2[t]:sbf = 1.\\no2[t]:sbf = 1.\\no2[t]:sbf = 1.\\nq\\nq\\n"
	FAIL_REGEX "${_iaw_none}")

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
# A bare call of a definition with a future operator in its body is not
# scoped under G beside another future operator: the call is expanded to F
# there, so G (p(1)) would be GF and the answers unsat.
add_raw_repl_test(implicit_always_warning-spec_file_call_of_sometimes_is_not_scoped
	"d=$(mktemp -d) && printf 'p(x:sbf) := F (o1[t]:sbf = x).\\no1 : sbf := out console.\\np(1:sbf) && G ([t >= 1] -> o1[t]:sbf = 0).\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; r=$?; rm -rf $d; exit $r"
	"o1\\[0\\] := 1" FAIL_REGEX "Error|nsat" REQUIRES hostfs)
add_repl_test(implicit_always_warning-repl_call_of_sometimes_is_not_scoped
	"p(x:sbf) := F (o1[t]:sbf = x). sat p(1:sbf) && G ([t >= 1] -> o1[t]:sbf = 0)"
	"%1: T[\r\n]" FAIL_REGEX "Error" NO_TRACE)
# TLSF INVARIANTS import under always: the circuit comes without the warning
add_raw_repl_test(implicit_always_warning-tlsf_invariants_are_silent
	"d=$(mktemp -d) && printf 'INFO { SEMANTICS: Mealy TARGET: Mealy }\\nMAIN { INPUTS { r; } OUTPUTS { g; } INVARIANTS { g <-> r; } }\\n' > $d/s.tlsf && ${TAU_RUN} import-tlsf $d/s.tlsf -o $d/s.tau && ${TAU_RUN} gen --aiger $d/s.tau && head -1 $d/s.aag; r=$?; rm -rf $d; exit $r"
	"\naag [0-9]+ [0-9]+ [0-9]+ [0-9]+ [0-9]+\n" FAIL_REGEX "${_iaw_none}"
	REQUIRES hostfs bv ltlsynt)
