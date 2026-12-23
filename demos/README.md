# Tau demos

Annotated REPL scripts that walk through the Tau Language, from basic syntax to
executing specifications. Each `.tau` file is a valid Tau REPL script: comments
start with `#` and are passed through to the REPL, which ignores them, except
while a run waits at its `continue? [Enter]/[q]:` prompt, where a comment line,
like any line but `q`, takes another step. The demos advance a run with a
`# step` line.

## Running a demo

Build the Release binary and step through a script with `run.sh`:

```sh
./dev preset release-tau   # from the repository root, produces build/release/tau
cd demos
./run.sh demo_1.1-basic_syntax_and_history.tau
```

`run.sh` feeds the script to the REPL one line at a time and waits for a
keypress between lines, so you can read each result before the next command
runs. Press `Ctrl-C` to stop early.

To run a script start to finish with no pauses, pipe it in directly:

```sh
../build/release/tau -X < demo_1.1-basic_syntax_and_history.tau
```

`-X` selects the line-oriented REPL, which is the one that behaves correctly
when standard input is a pipe rather than a terminal.

Run the demos from the `demos` folder. They read sample stream inputs from
`../tests/integration/test_files/` and from their own `fixture/` folder, and
write their output streams under `/tmp` (`demo_4.1-abstract_data_types.tau`
also writes to `/dev/stdout`), so they assume a \*nix filesystem layout. On
Windows, adjust those paths.

## The demos

| Demo | Topic |
|------|-------|
| `demo_0.1-rules_of_two_people.tau` | [Tutorial](../docs/tutorial.md), parts 1 to 3: a rule, a second author whose rule conflicts with it, and `valid`, which finds a rule nobody wrote |
| `demo_0.2-memory_and_promises.tau` | Tutorial, part 4: a press that is remembered (`wait[t-1]`), and a promise about the future (`sometimes`) |
| `demo_0.3-rules_that_change.tau` | Tutorial, part 6: rules given to the running program through `u` |
| `demo_0.4-a_rule_nobody_can_remove.tau` | Tutorial, part 7: orders that remove the rule meant to stop them, and a program that keeps it |
| `demo_0.5-numbers.tau` | Tutorial, part 5: numbers in braces, and why a bare `1` is the largest value |
| `demo_1.1-basic_syntax_and_history.tau` | Terms, formulas, quantifiers, constants, stream variables, a formula with no temporal operator read as `always`, the history store |
| `demo_1.2-commands_and_history.tau` | Normal forms (`dnf`, `cnf`, `nnf`, `mnf`, `onf`), `subst` (including multiple simultaneous pairs, and the warning for a pattern that matches nothing), `inst`, and history references as arguments, `subformulas` and `select` to work on one part of an expression, `help` and `help <command>` |
| `demo_1.3-recurrence_relations.tau` | Defining functions and predicates by recurrence relations, fixpoint calls and `fallback`, and the two errors of a definition: a relative offset the head does not bind, and an expansion that never settles |
| `demo_1.4-normalization.tau` | `normalize` and `qelim`: deciding validity, minimizing, and canonical output |
| `demo_1.5-temporal_reasoning.tau` | Deciding temporal specifications: `sat`, `unsat`, `valid` and `normalize` over `always`/`sometimes` and time constraints (`[t < n]`, `[t >= n]`, `[t > n]`, `[t <= n]`, `[t = n]`, `[t != n]`), `run` under time constraints, forward offsets `[t+1]`, reverse implication `<-` |
| `demo_1.6-repl_input_and_history.tau` | The REPL itself: `version`, `help examples`, `clear`, history references inside a formula (`sat %-1 && %`), and input over several lines with the continuation prompt `...>` |
| `demo_1.7-definition_heads.tau` | Definition heads (variables only, a case split written as a condition in the body, a repeated parameter), which head applies when two match a call (the more specific one, then the one defined first), and the definitions a specification carries |
| `demo_2.1-solver.tau` | `solve` and `lgrs`: satisfying assignments, splitters, Tau constants, and `lgrs` refusing arithmetic |
| `demo_2.2-solver-min_max.tau` | `solve --min` / `--max` and their long spellings `--minimum` / `--maximum`: minimum and maximum solutions, the error when none exists, over `tau`, `sbf` and `bv` |
| `demo_2.3-solver-bitvectors.tau` | Bitvector constants, modular arithmetic, shifts and the negated bitwise operators; the `min`/`max` builtins and their refusal on `sbf`; casts and precedence; division by zero; the negated comparisons `!<`, `!>`, `!>=`; `solve --bv[8]`; the options `lgrs-max-vars`, `bv-definitional-elimination` and `bv-solve-timeout` |
| `demo_2.4-exact_bitvector_arithmetic.tau` | The `bv-widening` option: exact (overflow-free) bitvector arithmetic, guard-free saturating `min`, casts as boundaries, the widest-type cap and its error, and a saturating stream accumulator |
| `demo_2.5-typed_widths_and_overflow_warnings.tau` | `overflow off` and `overflow on`: the width of a term as part of its type, casts, division by 0 in each mode, the directive inside a tau constant; the overflow warnings of `realizable` and the option `overflow-warnings` |
| `demo_3.1-interpreter_sbf.tau` | Executing specifications over `sbf` streams: the continue prompt, uninterpreted constants and definitions in a run, console and file I/O |
| `demo_3.2-interpreter_tau.tau` | Executing specifications whose streams carry Tau specifications |
| `demo_3.3-interpreter_fpbf.tau` | Draft sketch of a programmable-Boolean-function machine (not yet runnable) |
| `demo_3.4-interpreter_bitvectors.tau` | Executing specifications over bitvector streams: casts across widths, modular and saturating accumulation, widen-multiply-divide-narrow |
| `demo_3.5-updatable_specifications.tau` | Self-amending specifications: pointwise revision through the update stream `u`, the `this` stream, the revision options, and `output-prefer` |
| `demo_3.6-revisions_reading_played_steps.tau` | Updates that read the steps a run played (`o1[-1]`), the option `revision-history-steps`, and `ltl-verify-strategy` |
| `demo_4.1-abstract_data_types.tau` | Abstract data types: aliases, tuples, inheritance (`of (...) is` and its short form `/ (...) =`), member access, and tuple-typed streams on the console, in files and on `/dev/stdout`, with partial copies |
| `demo_4.2-adt_functions_and_predicates.tau` | Functions and predicates over tuple members: typed heads and parameters, mixed-algebra tuples, deep member paths, aliases in heads, a parameter of a tuple type, and the errors of an untyped definition and of an alias declared after the head |
| `demo_4.3-adt_recurrence_relations.tau` | Recurrence relations over tuple members: indexed and fixpoint calls, loops and `fallback`, bitvector members |
| `demo_4.4-adts_as_arguments.tau` | Whole tuple values as definition arguments: one parameter per flattened member, sub-tuples, mixed algebras, recurrences |
| `demo_4.5-named_and_tuple_constants.tau` | Named and typed uninterpreted constants (`<foo:c>`, `<:c>:sbf`), the constants `0:Point` and `1:Point`, a tuple-typed uninterpreted constant (`<:p>:Point`), and annotations after a member path |
| `demo_5.1-options_and_budgets.tau` | REPL options: `get`/`set` (also `set NAME = VALUE`)/`enable`/`disable`/`toggle`, `charvar`, severity, how `bv-widening` changes the answers of `sat`/`valid`/`normalize`/`solve`, `bv-max-width`, the resource budgets and the errors they give up with, the bitvector decision budgets (`bv-bitblast-*`, `bv-quantifier-free-decision`), `reset`, the two limits of a command (`time-limit`, `memory-limit`), and the options of synthesis: the strategy exports (`ltl-export-strategy`, `ltl-export-strategy-file`, `ltl-witness`), the `ltlsynt` switches (`ltl-simplification`, `ltl-synth-algo`, `ltl-decompose`, `ltl-minimize-strategy`, `ltl-strategy-max-states`), `ltl-propositions` (`atoms`, `subformulas`, `hybrid`), the caps of the pipeline (`ltl-self-check-steps`, `max-consistency-subsets`, `max-cover-products`, `ltl-max-observations`) and the `ltl` command |
| `demo_5.2-limits_and_refusals.tau` | A command that reaches `memory-limit`, and what tau refuses with its reason: reserved stream names, a pattern head called with a variable, two widths under `overflow off`, a member annotation of another type (every error on purpose) |
| `demo_6.1-ltl_operators_and_normalization.tau` | LTL temporal operators (`always`/`G`/`[]`, `sometimes`/`F`/`<>`, `until`, `release`, `weak_until`, `since`, `trigger` and their one-letter spellings, the past operators `once`/`O` and `historically`/`H`), parsing pitfalls, `whatis`, `normalize`/`qelim` on temporal formulas|
| `demo_6.2-ltl_satisfiability_and_realizability.tau` | Temporal `sat`/`valid`, `realizable`/`unrealizable`, classic synthesis benchmarks, a quantifier over a temporal formula, the `ltl` pipeline command, an assume-guarantee specification, `unrealizable_core` and `explain`, `ltl-semantics finite`, and a command that reaches `time-limit` |
| `demo_6.3-ltl_execution.tau` | Executing temporal specifications: `run N steps`, `memory`, `stop`, file and console streams, strategy execution of a nested liveness `G (F ...)`, and a run with a lookback |
| `demo_6.4-ltl_boolean_algebra_combinations.tau` | Temporal specifications over each Boolean algebra (`tau`, `sbf`, `bv[N]`, `qlt`, `qint`, `hsb`, `nlang`) and their mixtures |
| `demo_6.6-compositional_synthesis.tau` | `ltl-compositional`: a conjunction decided and played part by part |
| `demo_6.7-program_sets.tau` | The two algebras over specifications: formulas `{ S }:tau`, whose `'`, `&` and `\|` are the negation, conjunction and disjunction, and sets of programs `{ { S }:tau }`, whose `'`, `&` and `\|` are the complement, intersection and union; the same questions asked of both, `= 0` and `= 1` on each, a formula and a set refused in one term, the hidden streams `ltl` names, a `run` of a set, a set with no program that `run` refuses, and an uninterpreted constant in a set, and the semantic operators `-`, `&&&` and `\|\|\|` at the top level |
| `demo_6.8-reading_steps.tau` | How a specification reads its steps: no implicit `always` (a part without a future operator is read at step 0, with a warning that suggests `always`), `explicit` and `explicit_valid`, weak reads `x[t+1*]` over finite traces, fixed steps beside relative time under temporal operators |
| `demo_7.1-qint.tau` | The `qint` algebra: unions of rational intervals, complement, `solve` with `--min` and `--max` (and the error when no minimum exists), streams |
| `demo_7.2-qlt.tau` | The `qlt` dense order: `solve` (also `solve --qlt`), quantifiers and `realizable` |
| `demo_7.3-hsb.tau` | The `hsb` algebra: half-spaces, complement, meet, `solve`, streams, and a high coordinate index |
| `demo_7.4-nlang.tau` | The `nlang` algebra without a key: structural Boolean operations, the questions only the oracle answers, which without a key end with an error that names the missing key, and its options (`nlang-max-tokens`, `nlang-fallback`, `nlang-effort` and `nlang-cache-max` included) |
| `demo_8.1-gen_compile.sh` | Shell script: `tau gen`, `--aiger`, `tau compile`, `--machine` on a mirror spec, and `--compile-max-table-edges` |
| `demo_8.2-import_tlsf.sh` | Shell script: `tau import-tlsf` and `realizable` on the imported specs, and the refusal of Moore |
| `demo_8.3-command_line.sh` | Shell script: `-e`, `--error-quits`, spec files, the `TAU_<NAME>` environment variables and exit codes |
| `demo_8.4-command_line_flags.sh` | Shell script: `--help`, `--version`, `--license`, `-b`, `--print-types`, `-I`, `-x`, a specification read from standard input (`tau -`), and `tau codegen`, which builds nothing |
| `demo_9.1-python.py` | Python binding: decisions, interpreter stepping, vector streams, options (`option_names`, `set_ltl_propositions`), `unsat_core`, colours, `apply_preferences`, `reset` |
| `demo_9.2-javascript.js` | JavaScript binding: decisions, interpreter stepping, options (`option_names`, `set_option`) |
| `demo_9.3-python_streams_revisions_and_budgets.py` | Python binding: `set_severity`, file and console streams, revisions of an interpreter (`can_extend`, `update`), the budget setters and getters, `tref_count` (not run by the test suite) |
| `sample_demo.tau` | Minimal template for writing your own demo |

New to Tau? Read [the tutorial](../docs/tutorial.md); section 0 holds its demos.
The others are numbered by section, so read them in order within a section.

The `.sh` demos run from the `demos` folder and need a Release build; the
compile steps of `demo_8.1-gen_compile.sh` also build a C++ program. The `.py`
and `.js` demos need the Python module or the wasm library built, as their
headers say.

Several demos, the section 6 ones above all, call `ltlsynt` from
[Spot](https://spot.lre.epita.fr/) to decide formulas that contain `U`, `R`,
`W`, `S` or `T`, nested liveness such as `G (F ...)`, or, under `realizable`,
a `sometimes`. tau looks for `ltlsynt`
in the folder of the `spot-bin` option (`TAU_SPOT_BIN`), then in the Spot
folder of a Tau package, then on the `PATH`, and runs only an `ltlsynt` that
passes its checks for the Spot defects that the patched Spot of the package
fixes. Without one, such a command ends with a configuration error that names
`ltlsynt` and how to install it, and gives no verdict, and the
strategy-executing runs of `demo_6.3-ltl_execution.tau` cannot start. A wrong answer never occurs.

## How the test suite runs the demos

`tests/repl` runs every `.tau` demo as the ctest case `test_repl-demos-<name>`,
through `tests/repl/run_demo.sh`:

* it drops the comment lines and the lines containing `##`, and keeps the
  `# step` lines, which advance a run as they do when the whole demo is piped
  into the REPL;
* it maps `/tmp/` to a scratch folder of its own, so demos running in parallel
  do not share an output file;
* it runs `tau -X --error-quits`, so a demo fails at its first error. A demo
  that shows an error on purpose, such as a refusal it explains, is on the
  list of such demos in `tests/repl/commands/test_repl-demos.cmake` and runs
  without `--error-quits`.

The case passes when tau exits with 0 at the end of the demo. The `.sh`, `.py`
and `.js` demos are not run by the test suite.

## Writing a demo

Keep each line one REPL command (a line may hold several, each but the last
ended by a period, as in `demo_4.1-abstract_data_types.tau`), end the script
with `quit`, and put a short `#` comment before each command that says what it
shows and what it prints. Advance a run waiting at its continue prompt with a
`# step` line, and put no other comment line between a run and the `q` that
ends it, since the test suite drops it. `run.sh` and the test suite drop the
lines containing `##`, so use `##` for notes meant only for the reader of the
script.

Every command should run without an error; a demo that shows one on purpose
goes on the list in `tests/repl/commands/test_repl-demos.cmake`. Write
`always` around a formula that reads a stream at a relative step, so that no
command warns that it reads it as `always`. Put stream inputs in `fixture/` and
write output streams under `/tmp/`.
