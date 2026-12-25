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
set(_iaw_one "a part with no future temporal operator: Tau reads it at step 0 only, as TLSF and LTL do, not at every step; write ${_iaw_g} around it to state it at every step")
set(_iaw_once "no future temporal operator.*no future temporal operator|Error")
set(_iaw_none "no future temporal operator|Error")

# No implicit always: a specification starts at step 0, and a part without a
# future operator speaks of step 0 only, with a warning that suggests always.
# A past operator only: H(o1[t] = 0) at step 0 asks o1[0] = 0.
add_repl_test(implicit_always_warning-realizable_past_only
	"realizable H(o1[t]:sbf = 0)"
	"${_iaw_one} [(]value=[^\n]*o1\\[t\\]:sbf = 0[^\n]*[)]\n.*%1: T[\r\n]"
	FAIL_REGEX "${_iaw_once}" NO_TRACE REQUIRES ltlsynt)
# The left side of the equivalence is read at step 0 only, the right side at
# every step: a trace where (a S b) holds at step 0 and fails later refutes
# it. With always written on both sides it holds, with no warning.
set(_iaw_s "(o1[t]:bv[1] = 1) S (o2[t]:bv[1] = 1)")
add_repl_test(implicit_always_warning-valid_since_iff_always_since_is_F
	"valid (${_iaw_s}) <-> always (${_iaw_s})"
	"no future temporal operator: Tau reads (it|each) at step 0 only[^\n]*\n.*%1: F[\r\n]"
	FAIL_REGEX "%1: T|UNKNOWN|Error" NO_TRACE REQUIRES ltlsynt bv)
add_repl_test(implicit_always_warning-valid_always_since_on_both_sides_is_T
	"valid (always (${_iaw_s})) <-> always (${_iaw_s})"
	"%1: T[\r\n]"
	FAIL_REGEX "${_iaw_none}|%1: F|UNKNOWN" NO_TRACE REQUIRES ltlsynt bv)
add_repl_test(implicit_always_warning-sat_since_holds_at_step_0_only
	"sat (${_iaw_s}) && G ([t > 0] -> o2[t]:bv[1] = 0) && G ([t > 0] -> o1[t]:bv[1] = 0)"
	"no future temporal operator[^\n]*\n.*%1: T[\r\n]"
	FAIL_REGEX "%1: F|UNKNOWN|Error" NO_TRACE REQUIRES ltlsynt bv)
# a free t outside every temporal operator is refused, not read as always
add_repl_test(implicit_always_warning-bare_free_t_spec_is_refused
	"run 2 steps o1[t]:sbf = 0"
	"${_open}" FAIL_REGEX "${_answer}" NO_TRACE)
unset(_iaw_s)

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
	"sat ex x (x = 0)"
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
	"o1\\[0\\] := 1" FAIL_REGEX "Error|nsat" REQUIRES hostfs ltlsynt)
add_repl_test(implicit_always_warning-repl_call_of_sometimes_is_not_scoped
	"p(x:sbf) := F (o1[t]:sbf = x). sat p(1:sbf) && G ([t >= 1] -> o1[t]:sbf = 0)"
	"%1: T[\r\n]" FAIL_REGEX "Error|must be scoped|semantic error" NO_TRACE)
# The scoping check reads a formula that calls a definition written out:
# the calls expanded and the bare conjuncts scoped as at parse. It refuses
# such a formula exactly when it refuses the formula written out. A call of
# sometimes is so scoped: directly (above), through another definition, and
# under a negation.
add_repl_test(implicit_always_warning-repl_nested_call_of_sometimes_is_scoped
	"p(x:sbf) := F (o1[t]:sbf = x). r(x:sbf) := p(x). sat r(1:sbf) && G ([t >= 1] -> o1[t]:sbf = 0)"
	"%1: T[\r\n]" FAIL_REGEX "must be scoped|semantic error" NO_TRACE)
add_repl_test(implicit_always_warning-repl_negated_call_of_sometimes_is_scoped
	"p(x:sbf) := F (o1[t]:sbf = x). sat !p(1:sbf) && G ([t >= 1] -> o1[t]:sbf = 0)"
	"%1: T[\r\n]" FAIL_REGEX "must be scoped|semantic error" NO_TRACE)
# A part beside the call in its conjunct still needs a scope, as written
# out, and a call of a definition without a temporal operator is no scope.
add_repl_test(implicit_always_warning-repl_atom_beside_call_of_sometimes_is_refused
	"p(x:sbf) := F (o1[t]:sbf = x). sat (p(1:sbf) || o2[t]:sbf = 0) && G ([t >= 1] -> o1[t]:sbf = 0)"
	"too open|must be scoped by a temporal quantifier" FAIL_REGEX "%[0-9]+: [TF]" NO_TRACE)
add_repl_test(implicit_always_warning-repl_call_without_temporal_operator_is_refused
	"q(x:sbf) := o1[t]:sbf = x. sat q(1:sbf) && G ([t >= 1] -> o1[t]:sbf = 0)"
	"${_open}" FAIL_REGEX "%[0-9]+: [TF]" NO_TRACE)
# An atom at an absolute step has the same value at every step, so it needs
# no scope of its own: beside the call, and in the body of a definition that
# calls one with sometimes, as written out. With o1 = 0 at every step the
# alternative o2[0] = 0 alone makes the first formula hold. A part that reads
# a relative step in such a body still needs a scope (below).
add_repl_test(implicit_always_warning-repl_initial_atom_beside_call_of_sometimes_is_scoped
	"p(x:sbf) := F (o1[t]:sbf = x). sat (p(1:sbf) || o2[0]:sbf = 0) && G (o1[t]:sbf = 0)"
	"%1: T[\r\n]" FAIL_REGEX "must be scoped|semantic error|%1: F" NO_TRACE)
add_repl_test(implicit_always_warning-repl_initial_atom_in_body_of_call_is_scoped
	"p(x:sbf) := F (o1[t]:sbf = x). r(x:sbf) := p(x) || o2[0]:sbf = x. sat r(1:sbf) && G (o3[t]:sbf = 0)"
	"%1: T[\r\n]" FAIL_REGEX "must be scoped|semantic error|%1: F" NO_TRACE)
add_repl_test(implicit_always_warning-repl_initial_atom_in_nested_body_of_call_is_scoped
	"p(x:sbf) := F (o1[t]:sbf = x). r(x:sbf) := p(x) || o2[0]:sbf = x. s(x:sbf) := !r(x). sat s(1:sbf) && G (o3[t]:sbf = 0)"
	"%1: T[\r\n]" FAIL_REGEX "must be scoped|semantic error|%1: F" NO_TRACE)
# A definition parameter gets its time at each call. An argument at a
# fixed step keeps a comparison fixed. A relative read has to be bound
# everywhere it occurs after substitution, including through another call.
set(_fixed_body "r(x:sbf) := F (o1[t]:sbf = x) || o2[0]:sbf = x.")
add_repl_test(implicit_always_warning-repl_fixed_parameter_keeps_false_verdict
	"${_fixed_body} sat r(1:sbf) && G (o1[t]:sbf = 0) && o2[0]:sbf = 0"
	"%1: F[\r\n]" FAIL_REGEX "must be scoped|semantic error|%1: T" NO_TRACE)
add_repl_test(implicit_always_warning-repl_fixed_argument_in_fixed_comparison
	"${_fixed_body} sat r(o4[2]:sbf)"
	"%1: T[\r\n]" FAIL_REGEX "must be scoped|semantic error|%1: F" NO_TRACE)
add_repl_test(free_time-relative_argument_in_fixed_comparison
	"${_fixed_body} sat r(i1[t]:sbf)"
	"${_open}" FAIL_REGEX "%[0-9]+: [TF]|must be scoped" NO_TRACE)
add_repl_test(free_time-relative_argument_in_nested_fixed_comparison
	"${_fixed_body} s(y:sbf) := !r(y). sat s(i1[t]:sbf)"
	"${_open}" FAIL_REGEX "%[0-9]+: [TF]|must be scoped" NO_TRACE)
add_repl_test(free_time-relative_argument_bound_around_entire_call
	"${_fixed_body} sat G (r(i1[t]:sbf))"
	"%1: T[\r\n]" FAIL_REGEX "too open|must be scoped|semantic error" NO_TRACE REQUIRES ltlsynt)
add_repl_test(implicit_always_warning-repl_free_variable_of_a_body_needs_no_scope
	"${_fixed_body} s(y:sbf) := F (o1[t]:sbf = y) || o2[0]:sbf = x:sbf"
	"\\[2\\] s\\(y:sbf\\) := " FAIL_REGEX "must be scoped|semantic error"
	NO_TRACE)
# a free variable has one value at every step, so a fixed step compared with it
# needs no scope; `sat` refuses it because it is free
add_repl_test(implicit_always_warning-repl_free_argument_needs_no_scope
	"${_fixed_body} sat r(y:sbf)"
	"y is a free variable" FAIL_REGEX "must be scoped|semantic error|%1: [TF]" NO_TRACE)
unset(_fixed_body)
add_repl_test(implicit_always_warning-repl_atom_in_body_of_call_is_refused
	"p(x:sbf) := F (o1[t]:sbf = x). r(x:sbf) := p(x) || o2[t]:sbf = x. sat r(1:sbf) && G (o3[t]:sbf = 0)"
	"too open|must be scoped by a temporal quantifier" FAIL_REGEX "%[0-9]+: [TF]" NO_TRACE)
add_repl_test(implicit_always_warning-repl_scoped_body_of_call_is_scoped
	"p(x:sbf) := F (o1[t]:sbf = x). r(x:sbf) := p(x) && G (o2[t]:sbf = x). sat r(1:sbf) && G ([t >= 1] -> o1[t]:sbf = 0)"
	"%1: T[\r\n]" FAIL_REGEX "must be scoped|semantic error" NO_TRACE)
# A definition whose body calls one stated before it is checked written
# out too, as `r() := F (o1[t]:sbf = 1) && G (o2[t]:sbf = 0)` is: in the
# REPL and in a specification file.
add_repl_test(implicit_always_warning-repl_definition_calling_sometimes_is_scoped
	"p() := F (o1[t]:sbf = 1). r() := p() && G (o2[t]:sbf = 0). sat r()"
	"%1: T[\r\n]" FAIL_REGEX "must be scoped|semantic error|Error" NO_TRACE)
add_raw_repl_test(implicit_always_warning-spec_file_definition_calling_sometimes_is_scoped
	"d=$(mktemp -d) && printf 'p() := F (o1[t]:sbf = 1).\\no1 : sbf := out console.\\nr() := p() && G ([t >= 1] -> o1[t]:sbf = 0).\\nr().\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; r=$?; rm -rf $d; exit $r"
	"o1\\[0\\] := 1" FAIL_REGEX "Error|nsat|must be scoped" REQUIRES hostfs ltlsynt)
# The run of a file gives the warning once, also beside a part with a future
# operator, where building the specification gave it a second time.
add_raw_repl_test(implicit_always_warning-spec_file_is_warned_of_once
	"d=$(mktemp -d) && printf '(H (o1[t]:bv[1] = 1)) && (sometimes o2[t]:bv[1] = 1).\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; r=$?; rm -rf $d; exit $r"
	"no future temporal operator[^~]*o1\\[0\\] := 1"
	FAIL_REGEX "no future temporal operator[^~]*no future temporal operator"
	REQUIRES hostfs ltlsynt bv)
# A recursion that unrolls statically is written out to its end, however
# deep: each call lowers its constant index.
add_repl_test(implicit_always_warning-repl_deep_static_unroll_is_scoped
	"p[0](x:sbf) := F (o1[t]:sbf = x). p[n](x:sbf) := p[n-1](x). sat p[32](1:sbf) && G (o3[t]:sbf = 0)"
	"%1: T[\r\n]" FAIL_REGEX "must be scoped|semantic error|Error" NO_TRACE)
# A REPL line runs its commands in order: a formula is written out by the
# definitions in force when its command runs, not by one the line states
# after it. The sat below runs with the registered p, an atom at step 0, and
# holds (o1[0] = 1); read with the p the line states after it, under
# sometimes, it would not. With the registered p under sometimes it is
# scoped.
add_multiline_repl_test(implicit_always_warning-repl_definition_after_formula_is_not_read
	"%[0-9]+: T[\r\n]"
	"p() := o1[0]:sbf = 0"
	"sat !p() && G (o1[t]:sbf = 1). p() := F (o1[t]:sbf = 1)"
	FAIL_REGEX "%[0-9]+: F[\r\n]|must be scoped|semantic error")
add_multiline_repl_test(implicit_always_warning-repl_registered_definition_is_read
	"%[0-9]+: T[\r\n]"
	"p() := F (o1[t]:sbf = 1)"
	"sat (p() || F (o4[t]:sbf = 1)) && G (o3[t]:sbf = 0). p() := o1[0]:sbf = 1"
	FAIL_REGEX "must be scoped|semantic error")
# A formula written twice in a line is read in each command by the
# definitions in force when that command runs: the REPL reads each command
# of a line after the commands before it ran. The first sat below runs with
# the registered p under sometimes, which G o1[t] = 1 contradicts; the
# second runs after p is stated again, an atom at step 0, and holds, as the
# formula written out does.
add_multiline_repl_test(implicit_always_warning-repl_same_formula_read_per_command
	"%1: F[\r\n].*%2: T[\r\n]"
	"p() := F (o1[t]:sbf = 1)"
	"sat !p() && G (o1[t]:sbf = 1). p() := o1[0]:sbf = 0. sat !p() && G (o1[t]:sbf = 1)"
	FAIL_REGEX "%1: T|%2: F|must be scoped|semantic error")
# A definition command replaces the registered definition of its head when
# it runs, before the commands after it: a call there is written out by the
# new body, never read by the old one. Below, sat q() runs with
# q() := o1[t]:sbf = 0 and is refused as `sat o1[t]:sbf = 0` typed is; with
# p stated again under sometimes the formula is scoped, as
# `sat F (o1[t]:sbf = 1) && G (o3[t]:sbf = 0)` typed is.
add_multiline_repl_test(implicit_always_warning-repl_definition_stated_again_before_call_is_read
	"${_open}"
	"q() := o1[0]:sbf = 0"
	"q() := o1[t]:sbf = 0. sat q()"
	FAIL_REGEX "%[0-9]+: [TF][\r\n]")
add_multiline_repl_test(implicit_always_warning-repl_definition_stated_again_under_sometimes_is_read
	"%[0-9]+: T[\r\n]"
	"p() := o1[t]:sbf = 1"
	"p() := F (o1[t]:sbf = 1). sat p() && G (o3[t]:sbf = 0)"
	FAIL_REGEX "too open|must be scoped|semantic error")
# A specification's own definition of a head wins over the session's at its
# calls, whether the session's was stated earlier on the line or registered
# before it: the formula is written out by the specification's own, as
# `sat G (o1[t]:sbf = 1)` and `sat F (o1[t]:sbf = 1) && G (o3[t]:sbf = 0)`.
add_repl_test(implicit_always_warning-repl_spec_own_definition_wins_over_line_definition
	"q() := o1[t]:sbf = 0. sat q() := G (o1[t]:sbf = 1). q()."
	"%1: T[\r\n]" FAIL_REGEX "too open|must be scoped|semantic error|Error" NO_TRACE)
add_multiline_repl_test(implicit_always_warning-repl_spec_own_definition_wins_over_registered
	"%[0-9]+: T[\r\n]"
	"q() := o1[0]:sbf = 1"
	"sat q() := F (o1[t]:sbf = 1). q() && G (o3[t]:sbf = 0)."
	FAIL_REGEX "too open|must be scoped|semantic error")
# A history entry is read with the definitions in force when a command
# uses it, not those in force when it was stored: the sat below runs with
# p stated again, an atom at step 0, and holds as the formula written out
# does, whether the entry stands alone or inside a formula; read with the p
# under sometimes it was stored with, both alternatives would be
# contradicted. The call stands in a disjunction with sometimes, so the
# entry is scoped alike by both definitions of p. With p stated again under
# sometimes it is scoped.
add_multiline_repl_test(implicit_always_warning-repl_history_entry_read_with_definitions_in_force
	"%[0-9]+: T[\r\n]"
	"p() := F (o1[t]:sbf = 1)"
	"(!p() || F (o4[t]:sbf = 1)) && G (o1[t]:sbf = 1) && G (o4[t]:sbf = 0)"
	"p() := o1[0]:sbf = 0"
	"sat %1"
	FAIL_REGEX "%[0-9]+: F[\r\n]|must be scoped|semantic error")
add_multiline_repl_test(implicit_always_warning-repl_history_entry_in_formula_read_with_definitions_in_force
	"%[0-9]+: T[\r\n]"
	"p() := F (o1[t]:sbf = 1)"
	"(!p() || F (o4[t]:sbf = 1)) && G (o1[t]:sbf = 1) && G (o4[t]:sbf = 0)"
	"p() := o1[0]:sbf = 0"
	"sat %1 && G (o5[t]:sbf = 0)"
	FAIL_REGEX "%[0-9]+: F[\r\n]|must be scoped|semantic error")
add_multiline_repl_test(implicit_always_warning-repl_history_entry_read_with_scoped_definition_in_force
	"%[0-9]+: T[\r\n]"
	"p() := F (o1[t]:sbf = 1)"
	"(p() || F (o4[t]:sbf = 1)) && G (o3[t]:sbf = 0)"
	"p() := F (o2[t]:sbf = 1)"
	"sat %1"
	FAIL_REGEX "must be scoped|semantic error")
# A call beside sometimes whose body has a future operator is stored bare.
# With p stated again without one, the entry written out reads t outside
# every temporal operator: sat %1 is refused as too open (no implicit always
# is read into it). With p stated again under sometimes the entry is scoped
# as it runs.
add_multiline_repl_test(implicit_always_warning-repl_history_entry_with_bare_call_scoped_otherwise_now
	"${_open}"
	"p() := F (o1[t]:sbf = 1)"
	"p() && F (o1[t]:sbf = 0)"
	"p() := o1[t]:sbf = 1"
	"sat %1"
	FAIL_REGEX "%[0-9]+: [TF][\r\n]")
add_multiline_repl_test(implicit_always_warning-repl_history_entry_with_bare_call_scoped_as_now
	"%[0-9]+: T[\r\n]"
	"p() := F (o1[t]:sbf = 1)"
	"p() && F (o1[t]:sbf = 0)"
	"p() := F (o2[t]:sbf = 1)"
	"sat %1"
	FAIL_REGEX "must be scoped|semantic error")
# A formula stored in the history is a term, not a specification: it is
# stored as written, with a time t outside every temporal operator, also
# beside a past operator and no future one. It gets its time scope where a
# command uses it: under always it is decided; decided bare, alone or inside
# a formula, it is refused as too open, as the formula typed in its place is.
set(_iaw_frag "((o1[t]:sbf = 1) S (o2[t]:sbf = 1)) && o3[t]:sbf = 0")
add_repl_test(implicit_always_warning-repl_history_stores_past_fragment_with_free_t
	"${_iaw_frag}"
	"%1: [^\n]*o3\\[t\\]"
	FAIL_REGEX "too open|must be scoped|semantic error|Error" NO_TRACE)
add_multiline_repl_test(implicit_always_warning-repl_history_past_fragment_under_always_is_decided
	"%2: T[\r\n]"
	"${_iaw_frag}"
	"sat always %1"
	FAIL_REGEX "too open|must be scoped|semantic error|%2: F|Error"
	REQUIRES ltlsynt)
add_multiline_repl_test(implicit_always_warning-repl_history_past_fragment_decided_bare_is_refused
	"${_open}"
	"${_iaw_frag}"
	"sat %1"
	FAIL_REGEX "%[0-9]+: [TF][\r\n]")
add_multiline_repl_test(implicit_always_warning-repl_history_past_fragment_in_formula_decided_bare_is_refused
	"${_open}"
	"${_iaw_frag}"
	"sat %1 && G (o4[t]:sbf = 0)"
	FAIL_REGEX "%[0-9]+: [TF][\r\n]")
unset(_iaw_frag)
# A call that is a conjunct of the formula brings the bare conjuncts of its
# body among the conjuncts of the formula. A bare conjunct that reads t is
# refused there as too open, as the formula written out is
# (free_time-sat_bare_conjunct_beside_sometimes): the time check reads the
# formula written out before any scoping, and the check reads no `always`
# into it that the formula typed does not get. So directly, through a
# further call, and with the body reading the stream its F reads. Under a
# negation (beside another future operator or alone), beside a disjunct, or
# in the scope of a quantifier, it is refused as well.
add_repl_test(implicit_always_warning-repl_bare_conjunct_in_body_of_conjunct_call_is_too_open
	"q() := o1[t]:sbf = 0 && F (o2[t]:sbf = 1). sat q() && G (o3[t]:sbf = 0)"
	"${_open}" FAIL_REGEX "%[0-9]+: [TF]" NO_TRACE)
add_repl_test(implicit_always_warning-repl_bare_conjunct_in_nested_body_of_conjunct_call_is_too_open
	"p(x:sbf) := F (o1[t]:sbf = x). r(x:sbf) := p(x) && o2[t]:sbf = x. sat r(1:sbf) && G (o3[t]:sbf = 0)"
	"${_open}" FAIL_REGEX "%[0-9]+: [TF]" NO_TRACE)
add_repl_test(implicit_always_warning-repl_bare_conjunct_beside_own_sometimes_in_body_is_too_open
	"q() := o1[t]:sbf = 0 && F (o1[t]:sbf = 1). sat q() && G (o3[t]:sbf = 0)"
	"${_open}" FAIL_REGEX "%[0-9]+: [TF]" NO_TRACE)
# The future operator may come from another call: written out the formula
# is `o1[t]:sbf = 0 && F (o2[t]:sbf = 1)`, refused as too open, whether
# the definitions are stated on the line or registered before it.
add_repl_test(implicit_always_warning-repl_bare_call_beside_call_of_sometimes_is_too_open
	"q() := o1[t]:sbf = 0. r() := F (o2[t]:sbf = 1). sat q() && r()"
	"${_open}" FAIL_REGEX "%[0-9]+: [TF]" NO_TRACE)
add_multiline_repl_test(implicit_always_warning-repl_registered_bare_call_beside_call_of_sometimes_is_too_open
	"${_open}"
	"q() := o1[t]:sbf = 0. r() := F (o2[t]:sbf = 1)"
	"sat q() && r()"
	FAIL_REGEX "%[0-9]+: [TF]")
# The history stores either spelling. It is the decision that needs t bound.
add_multiline_repl_test(implicit_always_warning-repl_history_entry_bare_conjunct_of_body_is_too_open
	"%1: [^\n]*o3\\[t\\].*(${_open}|must be scoped by a temporal quantifier)"
	"q() := o1[t]:sbf = 0 && F (o1[t]:sbf = 1)"
	"q() && G (o3[t]:sbf = 0)"
	"sat %1"
	FAIL_REGEX "history is empty|%[0-9]+: [TF][\r\n]")
add_multiline_repl_test(implicit_always_warning-repl_history_entry_bare_conjunct_written_out
	"%1: [^\n]*o3\\[t\\].*(${_open}|must be scoped by a temporal quantifier)"
	"o1[t]:sbf = 0 && F (o1[t]:sbf = 1) && G (o3[t]:sbf = 0)"
	"sat %1"
	FAIL_REGEX "history is empty|%[0-9]+: [TF][\r\n]")
add_repl_test(implicit_always_warning-repl_bare_conjunct_in_body_of_negated_call_is_refused
	"q() := o1[t]:sbf = 0 && F (o2[t]:sbf = 1). sat !q() && G (o3[t]:sbf = 0)"
	"too open|must be scoped by a temporal quantifier" FAIL_REGEX "%[0-9]+: [TF]" NO_TRACE)
add_repl_test(implicit_always_warning-repl_bare_conjunct_in_body_of_disjunct_call_is_refused
	"q() := o1[t]:sbf = 0 && F (o2[t]:sbf = 1). sat (q() || F (o4[t]:sbf = 1)) && G (o3[t]:sbf = 0)"
	"too open|must be scoped by a temporal quantifier" FAIL_REGEX "%[0-9]+: [TF]" NO_TRACE)
add_repl_test(implicit_always_warning-repl_bare_conjunct_in_body_of_negated_call_beside_sometimes_is_refused
	"q() := o1[t]:sbf = 0 && F (o2[t]:sbf = 1). sat !q() && F (o4[t]:sbf = 1)"
	"too open|must be scoped by a temporal quantifier" FAIL_REGEX "%[0-9]+: [TF]" NO_TRACE)
add_repl_test(implicit_always_warning-repl_bare_conjunct_in_body_of_negated_call_alone_is_refused
	"q() := o1[t]:sbf = 0 && F (o2[t]:sbf = 1). sat !q()"
	"too open|must be scoped by a temporal quantifier" FAIL_REGEX "%[0-9]+: [TF]" NO_TRACE)
add_repl_test(implicit_always_warning-repl_bare_conjunct_in_body_of_quantified_call_is_refused
	"q() := o1[t]:sbf = 0 && F (o2[t]:sbf = 1). sat all x:sbf (q() && G (o3[t]:sbf = x))"
	"too open|must be scoped by a temporal quantifier" FAIL_REGEX "%[0-9]+: [TF]" NO_TRACE)
# A call that does not expand statically, here a recursion that does not
# end, is read as an atom, and gives no verdict.
add_repl_test(implicit_always_warning-repl_call_of_unending_recursion_is_refused
	"p() := F (o1[t]:sbf = 1) && G (p()). sat p() && G (o3[t]:sbf = 0)"
	"must be scoped by a temporal quantifier|Error" FAIL_REGEX "%[0-9]+: [TF]" NO_TRACE)
# TLSF INVARIANTS import under always: the circuit comes without the warning
add_raw_repl_test(implicit_always_warning-tlsf_invariants_are_silent
	"d=$(mktemp -d) && printf 'INFO { SEMANTICS: Mealy TARGET: Mealy }\\nMAIN { INPUTS { r; } OUTPUTS { g; } INVARIANTS { g <-> r; } }\\n' > $d/s.tlsf && ${TAU_RUN} import-tlsf $d/s.tlsf -o $d/s.tau && ${TAU_RUN} gen --aiger $d/s.tau && head -1 $d/s.aag; r=$?; rm -rf $d; exit $r"
	"\naag [0-9]+ [0-9]+ [0-9]+ [0-9]+ [0-9]+\n" FAIL_REGEX "${_iaw_none}"
	REQUIRES hostfs bv ltlsynt)
