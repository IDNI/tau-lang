# Design notes

How the larger parts of Tau are built, and why they are built so. A page says what the
part does and how it is put together. Most say too what else was considered and why it was
not taken, what has to stay true when it is changed, and what is known to be missing.

| page | part | code |
|---|---|---|
| [parse_tree.md](parse_tree.md) | from the grammar to a typed tree | `parser/tau.tgf`, `src/tau_tree_from_parser.tmpl.h` |
| [temporal_decisions.md](temporal_decisions.md) | how `sat`, `realizable` and `run` decide: the routes, the data game, `ltlsynt` | `src/satisfiability.*`, `src/ltl_aba*`, `src/backends/spot` |
| [fixpoint_route.md](fixpoint_route.md) | the game of a specification built from the formula itself | `src/fixpoint_*` |
| [time.md](time.md) | every statement starts at step 0; reads before it | `src/tau_tree_extractors.tmpl.h`, `src/early_time.*` |
| [definitions.md](definitions.md) | which rule takes a call, parameter types, recurrences, fixed points and loops | `src/nso_rr.*`, `src/ba_types_inference.tmpl.h`, `src/normalizer.tmpl.h` |
| [tau_algebra.md](tau_algebra.md) | type `tau`: sets of programs, `\|\|\|`, `&&&`, `-`, hidden streams | `src/boolean_algebras/tau`, `src/program_set.*` |
| [revision.md](revision.md) | updating a running specification | `src/interpreter.*`, `src/pointwise_revision.h` |
| [function_quantifiers.md](function_quantifiers.md) | `ex f`, `all f` over Boolean functions | `src/second_order` |
| [operators.md](operators.md) | hemimorphisms, homomorphisms and other operators between algebras, bound or constant | `src/second_order` |
| [numbers.md](numbers.md) | `int[n]`, `float[e,p]`, `overflow` | `src/boolean_algebras/bv`, `src/floating_point` |
| [strings.md](strings.md) | the type `str`: strings compared for equality only | `src/boolean_algebras/str` |
| [generated_programs.md](generated_programs.md) | `tau gen` and `tau compile`: a program is data for the library | `src/program_main.*`, `src/tau_compile.*`, `src/cpp_codegen.*` |
| [library.md](library.md) | the engine inside another program: clone, query, limits, determinism | `src/api.h`, `bindings/` |
| [same_answer.md](same_answer.md) | the same answer in every run: orders, fresh names, memos | `src/tau_tree.h`, `src/tau_tree_builders.*`, `scripts/check-walk-order.py` |
| [messages.md](messages.md) | errors, warnings and hints: what each one owes its reader | `src/tau_diagnostics.h`, `src/parse_error_hint.h`, `src/typed_line_note.h` |
| [decision_loop.md](decision_loop.md) | one loop over all rules that take a quantifier out of a formula without time | `src/decision_loop.*` |
| [element_systems.md](element_systems.md) | Horn and two-literal systems over elements: a condition and a witness | `src/anti_prenex/eliminate/horn.*`, `src/anti_prenex/eliminate/two_literals.*`, `src/anti_prenex/eliminate/competing.*` |
| [anti_prenex.md](../../anti_prenex.md) | elimination of quantifiers over elements, a full specification of the algorithm | `src/anti_prenex` |

Related: [README](../../README.md) is the language for its users,
[AGENTS.md](../../AGENTS.md) the map of the code and the build,
[adding_base_bas.md](../adding_base_bas.md) how to add an algebra,
[tau_tree.md](../tau_tree.md) and [tau_result.md](../tau_result.md) the two types that
are everywhere.

## The way of a specification

```
text ─ parse ─ link ─ types and definitions ─ start at step 0
                                             │
                     ┌───────────────────────┴───────────────────────┐
              is there a program?                             play it: run
        route 1  direct fixpoints                 build a program for the specification
        route 2  direct game per path                      │
        route 3  ltlsynt, then the data game               │
                     │                             a value on u: revise, go on
                     └── every question about data ────────┘
                                  │
             normalizer ─ anti-prenexing ─ solver ─ the algebras (sbf, tau, bv, qlt, ...)
```

The temporal game has finitely many positions even on infinite traces.
The data at a position can range over an infinite type. A positive
verdict alone need not supply an executable strategy.

## Decisions that hold everywhere

**An answer is meant to be yes, no, a program, an error of the user, or a limit the user
set.** The README names the few questions that still end undecided. An "unknown" that
comes from a bound of Tau's own is a bug, wherever one appears. Bounds inside the engine
choose a method, never an answer.

**What is supported is meant to be closed under `!`, `&&` and `||`.** A specification is an
element of an algebra, so its complement and its union with another one should be decided
too. A refusal may depend on *which* features a formula has. It should not depend on whether
they stand under a negation, how often they occur, or how hard the formula is. See
[temporal decisions](temporal_decisions.md) for the cases that remain undecided.

**The same input gives the same output**, on every machine and in every session. See
[same_answer.md](same_answer.md) for what this asks of the code and where it does not hold
yet. `nlang` is the exception by nature: its answers come from a language model outside.

**What is ambiguous is refused, not guessed**: a `t` under no temporal operator, a read
before step 0 that decides something, a function whose algebra nothing gives. People add
requirements without talking to each other. A guess that helps one writer changes the
meaning of what another one wrote.

**Atomless is not two-valued.** `sbf`, `tau`, `qint` and `hsb` have elements strictly
between 0 and 1, and below every nonzero element a smaller one. Reasoning that is right
for bits is often wrong there, and the other way round.

**Look for the easy case first, at every step.** One step of elimination is exact in every
algebra as long as at most one inequation meets the variable (the *Horn* case, see
[function_quantifiers.md](function_quantifiers.md#why-it-is-done-this-way)). Much of what
people write is of this kind, sometimes behind a spelling that hides it.

**Tests have a judge of their own.** The expected answers of a new feature come from a
program that shares no code with it. The oracles in `tests/` use enumeration for
functions, operators and string equality (`second_order_oracle`,
`operators_oracle`, `string_oracle`), an explicit game solver
(`temporal_oracle`) and exact arithmetic (`numeric_oracle`).

**No library under the GPL is linked.** Spot runs as a separate program, and `NOTICE.txt`
lists what is linked.

## Adding to these pages

A change to one of these parts updates its page in the same commit. Say what else was
possible and why it was not taken, which measurement it rests on, and what a later change
must not break. Comments in the code say what the code cannot say itself; the reasons
between alternatives belong here. A new page is worth writing for a part that somebody will
change without having been there when it was built. Keep it short and start with an example.

## Words

| word | meaning |
|---|---|
| realizable | some program meets the specification whatever the inputs are |
| letter | a formula about the values of one step and the few steps before it |
| region | the set of histories from which the program can still win |
| lookback | how many steps back a formula reads: 2 for `o1[t-2]` |
| part | the clauses of a specification that share an output |
| alternative | one of the ways a part is played after a revision, strongest first |
| coefficient | the value of a Boolean function at arguments that are all 0 or 1 |
| Horn | at most one inequation meets the variable that is being removed |
| atomless | below every nonzero element there is a smaller nonzero one |
| pack | the algebras a build contains |
| hook | a rewriting that runs when a node of the tree is built |
