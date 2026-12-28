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

`G (o1[t] = i1[t-1])` starts at step 0 and reads `i1` before step 0 there, so `run`
refuses it. For a copy due from step 1, write `G ([t > 0] -> o1[t] = i1[t-1])`.
To delay a whole rule put all its outputs under the guard, including any
constant outputs. `interpreter::make_interpreter` also takes a fragment with
free time, such as `o1[t] = o1[t-1]`, and does not start it
(`run_program::from_formula`). `run` and the prompt refuse such a formula:
`t` must stand under a temporal operator.

## Decisions

`api::sat`, `unsat`, `realizable`, `unrealizable`, `valid`, `valid_spec` and
`unsat_core` start a formula at step 0 too, whether they are given a text, a
tree or a handle. `verdict_from_zero` marks each comparison that reads a step
before step 0 (`read_with_bounds`). It refuses, and names the reads that matter,
when the reading with every mark false and the one with every mark true differ on
some trace. Otherwise it decides validity on the first and the other questions on
the second. `unsat_core` refuses a read before step 0 that is left open: its parts
are asked one by one, and such a read can matter to one part and not to another.

A caller whose formula is started already says so: the prompt, the text
entries, and `decide_sat`, `decide_realizable` and `decide_valid`, which take
no other. A second start would refuse the streams that Tau has added itself,
as in a compiled set of programs.
