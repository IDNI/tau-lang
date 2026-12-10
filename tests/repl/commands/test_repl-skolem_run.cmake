# skolem-run (TAU_SKOLEM_RUN): the outputs of a step from terms compiled
# once per part. With TAU_SKOLEM_STATS the run ends with the counters of
# the steps the terms decided and of those the solver decided.
include(add_repl_test)

# A tau step whose inequations need the general branch goes to the solver
# exactly as without the option, the probe of the alternatives included:
# the solver calls number the fresh constants, so their names are the same
# with the option off and on.
set(_skolem_split_values "o1\\[0\\] := <:split4> = 0[\r\n].*o2\\[0\\] := <:split4> = 0[\r\n].*o1\\[1\\] := <:split8> = 0[\r\n].*o2\\[1\\] := <:split8> = 0[\r\n].*o1\\[2\\] := <:split12> = 0[\r\n].*o2\\[2\\] := <:split12> = 0[\r\n]")
add_repl_test(skolem_run-general_branch_split_names_off
	"o1:tau := out console. o2:tau := out console. run 3 steps G (o1[t] != 0 && o1[t] != 1 && o2[t] = o1[t])."
	"${_skolem_split_values}"
	NO_TRACE)
add_repl_test(skolem_run-general_branch_split_names_on
	"o1:tau := out console. o2:tau := out console. run 3 steps G (o1[t] != 0 && o1[t] != 1 && o2[t] = o1[t])."
	"${_skolem_split_values}.*skolem-run: 0 steps by terms, 3 by the solver, 1 parts compiled \\(1 eligible\\).*skolem-run: solver steps: 0 warm-up, 0 part not compiled, 0 value not in memory, 0 evaluation not ground, 3 general inequation branch[\r\n]"
	NO_TRACE ENV TAU_SKOLEM_RUN=true TAU_SKOLEM_STATS=1)

# The terms decide every step after the warm-up, in each algebra they
# compile, with the values of the option off; TAU_SKOLEM_VERIFY checks each
# decided step against the step formula.
set(_skolem_tf "${CMAKE_SOURCE_DIR}/tests/integration/test_files")
set(_skolem_sbf_cmd "i1:sbf := in file(\\\"${_skolem_tf}/sbf-alternating_zeros_and_ones-length_10.in\\\"). o1:sbf := out console. o2:sbf := out console. run 4 steps G (o1[t] = (i1[t] | {a}:sbf) && o2[t] = (o1[t] & o2[t-1]')).")
set(_skolem_sbf_values "o1\\[1\\] := a[\r\n].*o2\\[1\\] := a[\r\n].*o1\\[2\\] := 1[\r\n].*o2\\[2\\] := a'[\r\n].*o1\\[3\\] := a[\r\n].*o2\\[3\\] := a[\r\n]")
add_repl_test(skolem_run-sbf_terms_off "${_skolem_sbf_cmd}" "${_skolem_sbf_values}"
	NO_TRACE)
add_repl_test(skolem_run-sbf_terms_on "${_skolem_sbf_cmd}"
	"${_skolem_sbf_values}.*skolem-run: 3 steps by terms, 1 by the solver, 1 parts compiled \\(1 eligible\\). verified 3, verification failed 0[\r\n].*skolem-run: solver steps: 1 warm-up, 0 part not compiled, 0 value not in memory, 0 evaluation not ground, 0 general inequation branch[\r\n]"
	NO_TRACE ENV TAU_SKOLEM_RUN=true TAU_SKOLEM_STATS=1 TAU_SKOLEM_VERIFY=1)

set(_skolem_tau_cmd "i1:tau := in file(\\\"${_skolem_tf}/tau-named_a_to_j-length_10.in\\\"). o1:tau := out console. o2:tau := out console. run 3 steps G (o1[t] = (i1[t] | {<:z> = 0}:tau) && o2[t] = o1[t]').")
set(_skolem_tau_values "o1\\[0\\] := <:z> = 0 \\|\\| <:a> = 0[\r\n].*o2\\[0\\] := <:z> != 0 && <:a> != 0[\r\n].*o1\\[1\\] := <:z> = 0 \\|\\| <:b> = 0[\r\n].*o2\\[1\\] := <:z> != 0 && <:b> != 0[\r\n].*o1\\[2\\] := <:c> = 0 \\|\\| <:z> = 0[\r\n].*o2\\[2\\] := <:c> != 0 && <:z> != 0[\r\n]")
add_repl_test(skolem_run-tau_terms_off "${_skolem_tau_cmd}" "${_skolem_tau_values}"
	NO_TRACE)
add_repl_test(skolem_run-tau_terms_on "${_skolem_tau_cmd}"
	"${_skolem_tau_values}.*skolem-run: 3 steps by terms, 0 by the solver, 1 parts compiled \\(1 eligible\\). verified 3, verification failed 0[\r\n].*skolem-run: solver steps: 0 warm-up, 0 part not compiled, 0 value not in memory, 0 evaluation not ground, 0 general inequation branch[\r\n]"
	NO_TRACE ENV TAU_SKOLEM_RUN=true TAU_SKOLEM_STATS=1 TAU_SKOLEM_VERIFY=1)

set(_skolem_qint_cmd "o1:qint := out console. o2:qint := out console. run 3 steps G (o1[t] = (o1[t-1] | {[0, 1)}:qint) && o2[t] = o1[t]').")
set(_skolem_qint_values "o1\\[1\\] := \\[0, 1\\)[\r\n].*o2\\[1\\] := \\[-inf, 0\\) \\| \\[1, \\+inf\\)[\r\n].*o1\\[2\\] := \\[0, 1\\)[\r\n].*o2\\[2\\] := \\[-inf, 0\\) \\| \\[1, \\+inf\\)[\r\n]")
add_repl_test(skolem_run-qint_terms_off "${_skolem_qint_cmd}" "${_skolem_qint_values}"
	NO_TRACE)
add_repl_test(skolem_run-qint_terms_on "${_skolem_qint_cmd}"
	"${_skolem_qint_values}.*skolem-run: 2 steps by terms, 1 by the solver, 1 parts compiled \\(1 eligible\\). verified 2, verification failed 0[\r\n].*skolem-run: solver steps: 1 warm-up, 0 part not compiled, 0 value not in memory, 0 evaluation not ground, 0 general inequation branch[\r\n]"
	NO_TRACE ENV TAU_SKOLEM_RUN=true TAU_SKOLEM_STATS=1 TAU_SKOLEM_VERIFY=1)
