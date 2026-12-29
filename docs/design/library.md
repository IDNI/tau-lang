# The engine inside another program

Code: `src/api.h` (`take_step`, `query`, `clone`, `checkpoint_of`, `restore`,
`last_update`, `set_console`), `src/interpreter.h` (`run_fixed` ... `run_streams`,
`whole_or_nothing`), `src/global_limits.h` (`call_limits`, `cancel_token`),
`bindings/python/`. The user's view is in the README, [The C++ API and language
bindings](../../README.md#the-c-api-and-language-bindings).

## The case it is built for

A server runs a specification for months, takes rules from people it does not trust,
and has several copies that must agree on every output. It needs more than "run this
file":

```python
i = tau.get_interpreter("always (u[t] = i0[t] && o1[t]:bv[8] = i1[t]:bv[8]).").unwrap()
i.query({"i0": "F.", "i1": 200})         # what would happen? nothing changes
r = i.step({"i0": rule, "i1": 1}).unwrap()
r.update.status, r.update.reason         # 'refused', 'unsat'
r.missing                                # inputs the step needs; then no step was taken
```

What such a host cannot do itself is what the engine has to give: go back, ask without
acting, know what became of a rule, stop a call, and get the same answer everywhere.

## Why it is done this way

**A run is a value.** The data of `interpreter` is sorted into groups by what changes it:
what it was built with, what an update changes, what a step changes, what is computed
from these, what lives for one call, and its streams. A clone copies the first five and
has no streams. A member declared outside the groups does not compile, because the
mistake to prevent is a new member that a copy forgets. The alternative, writing a run
out as text and building it again, loses the history: a rule that reads `[t-1]` would
start without it.

**`query` is a step on a clone that is thrown away.** One code path answers "what would
happen" and "do it", so the two cannot differ. Large things that never change, such as a
solved game, are shared between copies. A strategy therefore keeps no position in
itself: the player of a run holds its place and hands it in.

**A step is taken whole or not at all.** An error, a limit, a cancelled call or a refused
input leaves the run as it was (`whole_or_nothing`). Before, a failed step undid the
memory and not the position of the strategy, so a second try could start from the wrong
place. What a stream took in or gave out stays; a stream gives a repeated step the same
value again.

**A missing input is named, never filled in.** A default would make a wrong input look
like a right one.

**A refused input ends the run only when it is a row of a file.** Each row of a file belongs
to one step, so skipping it would leave that step without its value, and a script that feeds
the file has to notice a mistake: the run ends with the error and exit code 1. On the console
and through the library, where many can feed one run, the input is refused and the run goes on.

**An update has a result**: `none`, `applied`, `unchanged`, `refused` with a reason. A host
had to read `u = F` and guess. `unchanged` is said only when it was proved.

**The library can be quiet.** With the console off the engine writes no message and no
output to the standard streams of the process: messages go to the handler that the host
sets, and nowhere without one. A library that writes to a pipe nobody reads stops its
host. The Python module turns the console off when it is loaded and puts the messages
into the report of the call; the C++ library starts with the console on, as the `tau`
program uses it.

**A decision restores stream types.** A decision (`sat`, `unsat_core`, ...)
and a build from text use `definitions_scope`. A stream type inferred there
lasts only for that call. Without it, asking about one rule changed which rules were
accepted later.

**A call and the definitions it reaches are typed together.** `apply_defs` and
`apply_all_defs` use `join_registered_definitions` to put them in one specification.
An open parameter takes one type for all calls of the
[definition](definitions.md#the-type-of-a-definition). With `p(x) := x = 0`,
`p(z:sbf)` and `p(w:tau)` conflict. A declared `tau` parameter gives a bare
zero its type even when the caller leaves other terms open.
As at the prompt, `infer_ba_types` types the specification and
`get_nso_rr` checks the calls before `nso_rr_apply` expands them.
The store keeps a definition with its types and as it was typed, as the prompt does,
and `get_definition` gives back the simplified tree. With `p(x) := x = x` the call
`p(o1[t-1])` depends on a step before the first one. A decision asks that of the text
before it simplifies anything, and a body simplified in the store would have lost the
read. `apply_all_defs` simplifies the bodies it joins.
Decisions collect the free elements and functions of the main formula and
the bodies it reaches in one list. Normalization and quantifier elimination
can return a formula with those names still free.

**The bounds are the user's: time and memory.** No hidden bound ends a decision. One that
turned into "unknown" would make the answer depend on the engine's version. Limits can be
given per call, with a token that another thread can cancel. A call that is cancelled ends
as one that reached a limit does.

**A limit is thrown; everything else is returned.** It can be found inside a
callback of the solver or deep in a tree walk, where a returned error would have to
pass through code that cannot carry it. It never leaves an entry of `api`. Any other
failure travels in `result<T>`, with a report.

**Time limits on bit-vector searches.** With fork, a search under a command
deadline or `bv-solve-timeout` goes to a child, which the parent can stop even
during preprocessing. A successful model search returns the values through
shared memory. A child costs more than most small searches, so a small circuit
(`bv_slice_first`) gets 100 ms in the process before. With only cancellation or a
memory limit every verdict search gets them, and a search for a model checks the
limits between attempts of doubling length in the process.

Without fork, including on Windows, Tau checks the limits around the call
and gives cvc5 a time limit for the search. Preprocessing can run past
the deadline before cvc5 checks its clock. Tau discards a late answer.
The earlier of the question and command deadlines applies to every attempt.
A cut-off search supplies neither a verdict nor a model. If the child fails,
Tau reports its error. Repeating the search in the parent could crash the
session.

**One call at a time.** The store of trees is shared by the process. The C++ API does not
synchronize: a host with several threads has to let one call in at a time. The Python
module does that itself, so that calls take turns, and releases Python's own lock while it
waits and works, always in the order "release Python's lock, then take the engine's", or
two threads could wait for each other.

**The same outputs on every machine and in every session**, but for `nlang`, whose
answers come from a language model outside. The rule and how the code keeps it are in
[same_answer.md](same_answer.md); in short:

- Orders come from a hash of names and values that Tau computes itself. `std::hash`
  differs between standard libraries, and hash order shows in printed output and in the
  choice of the solver.
- The coordinates of an optimum come from the typed question before simplification.
  The REPL and the string API both pass the original argument to `solve_as_written`.
  At a stored value only its parameters enter the list, in place, once per name.
  Each candidate keeps the endpoint used to compare a coordinate left free on its path.
- Budgets inside the engine count work, not time.
- Names the engine makes for its hidden streams come from the run alone and not from
  what the process did before.
- Floating point is computed by Tau (see [numbers.md](numbers.md)).

## What must stay true

- A new member of `interpreter` goes into a group. A new `step_provider` implements
  `clone()`; it is pure so that none can forget it. One that keeps a state between steps
  must also override `place()`, and that the compiler does not ask for: without it a
  failed step leaves the strategy moved.
- A step works in place and is put back on failure. What it wrote to a stream before that
  stays written, and a step that is taken again writes it again.
- An entry of `api` that does work opens a budget (`with_budget`). One that answers a
  question about a text, and a build from text, also open a `definitions_scope`. A
  caller that uses the functions below `api` has to do both itself (`tau_lang_api.h`).
- A live interpreter keeps its trees alive during a sweep (`live_registry`). Whoever holds
  trees elsewhere uses `htref`.
- A checkpoint belongs to one run and its clones. Any other is refused.

## What is missing

- Reading a specification into a tree or a `tau_spec` still types its streams for the
  ones built after it, until `reset_definitions`. A build from text restores
  stream types but keeps the types taken by registered definitions.
- A checkpoint lives in memory and cannot be written to a file.
- A run that is revised often keeps replaced rules as alternatives that add nothing, so its
  specification grows (see [revision.md](revision.md)).
- What a copy of a run costs beside a step has not been measured.
- `api.h` is not stable yet.

## Where it is checked

`tests/api/test_api-clone.cpp`, `-failed_step`, `-update_result`, `-cancel`,
`-statements`, `-hidden_names`, `-registered_definitions`, `-tref_api`,
`tests/bindings/python/test_clone.py`,
`test_failed_step.py`. The expected answers of a clone or a restored run come from a
fresh run that replays the same steps.
