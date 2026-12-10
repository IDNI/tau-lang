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
	"${_skolem_split_values}.*skolem-run: 0 steps by terms, 3 by the solver, 1 parts compiled \\(1 eligible\\)"
	NO_TRACE ENV TAU_SKOLEM_RUN=true TAU_SKOLEM_STATS=1)
