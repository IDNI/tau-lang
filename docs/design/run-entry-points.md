# Where a specification starts

A formula given to `interpreter::make_interpreter`, `run` or
`api::get_interpreter` starts at step 0. The same applies to a main
formula supplied by `tau_spec::add`. For text the parser writes out
the first steps. The prompt and the verdict self-check pass their
already started specifications to `interpreter_from_spec`.

`run_program` keeps the expanded rules for updates and the normal form
for play. An update with no earlier samples starts on its own clock. An update
that reads a previous sample uses the run’s history before normalization.
A table interpreter takes an existing strategy and has no formula to read.

## Delaying a rule

For a copy due from step 1, write `G ([t > 0] -> o1[t] = i1[t-1])`.
To delay a whole rule put all its outputs under the guard, including any
constant outputs. The invariant-body constructor takes a fragment such as
`o1[t] = o1[t-1]`. A specification passed to `run` needs a temporal
operator around `t`.

## Decisions

`api::sat`, `unsat`, `realizable`, `unrealizable`, `valid`, `valid_spec` and
`unsat_core` start a formula at step 0 too, whether they are given a text, a
tree or a handle. `verdict_from_zero` requires the strongest and weakest
readings to agree on every trace. It then uses the strong reading for
validity and the weak one otherwise. `unsat_core` requires all reads
to be settled.

A caller whose formula is started already says so: the prompt, the text
entries, and `decide_sat`, `decide_realizable` and `decide_valid`, which take
no other. A second start would refuse the streams that Tau has added itself,
as in a compiled set of programs.
