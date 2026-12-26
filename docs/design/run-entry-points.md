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

## Callers that used an implicit delay

The delay, latch, counter and strategy tests used rules such as
`G (o1[t] = i1[t-1])` with the first copy due at step 1. The tests now
give that start as `G ([t > 0] -> o1[t] = i1[t-1])`. In the multi-output
cases the whole rule had the delay, including any constant output in it.
The tests of invariant bodies in `test_integration-interpreter.cpp` also
pass fragments such as `o1[t] = o1[t-1]` to the constructor. A fragment
has no temporal scope. The prompt and `run` refuse free time.

## Decisions

`api::sat`, `unsat`, `realizable`, `unrealizable`, `valid`, `valid_spec` and
`unsat_core` start a formula at step 0 too, whether they are given a text, a
tree or a handle. `verdict_from_zero` reads it with a mark for each comparison
that is left open before step 0 and asks the bound that settles the verdict,
as the prompt does. `unsat_core` takes no open read, as at the prompt: a read
can matter to one part and not to another.

A caller whose formula is started already says so: the prompt, the text
entries, and `decide_sat`, `decide_realizable` and `decide_valid`, which take
no other. A second start would refuse the streams that Tau has added itself,
as in a compiled set of programs.
