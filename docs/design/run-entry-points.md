# Reading a specification for execution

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

## Other C++ entries

These are examples from reading the entry points, with infinite traces.
A tree here means a formula read by `api::get_formula` before a command
has started it. The handle overloads forward to the tree overloads.

| Entry | Example | Difference from the prompt |
| --- | --- | --- |
| `sat`, `realizable`, `unsat`, `unrealizable` on trees | `G o1[t-1]:sbf = 0` | The delayed rule has a constant-zero program. The prompt refuses the missing comparison. |
| `valid`, `valid_spec` on trees | `G o1[t-1]:sbf = 0` | The delayed rule has a counterexample. The prompt refuses the missing comparison. |
| `unsat_core(tref)` | `G o1[t-1]:sbf = 0` | The delayed rule has an empty core. The prompt refuses the read before looking for a core. |
| `sat`, `realizable`, `unsat`, `unrealizable` on strings | `(G o1[t] = 1) && (G (o1[t-1] = 1 -> o1[t] = 1))` | The text reader can refuse the comparison before the decision. The prompt gives T, T, F, F respectively. |
| `valid`, `valid_spec` on strings | `(G (o1[t] = 1 && o2[t-1] = 1)) -> (G o1[t] = 1)` | The text reader can refuse the comparison. The prompt gives T. |
