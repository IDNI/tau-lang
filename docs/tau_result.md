# `result<T>` — the public API's return type

Every `api<node>` operation that can fail returns `result<T>`: the value, or a
structured `report` saying why not. Failure is no longer a null `tref`, an empty
`std::optional`, or a line on stdout. The report also carries timings and
counters, so a run's numbers travel with its errors.

Include `src/tau_diagnostics.h`. It aliases the parser library's types into
`idni::tau_lang` — `result<T>`, `report`, `code`, `attr`, `diag_sink(s)` — and
adds `TAU_TRY`, `TAU_TRY_OR`, `step_awaiting_input()`, `report_has_code()`.
Full reference: `external/parser/docs/diagnostics.md`.

## One name per concept

A function that can build a report returns `result<T>`. It has no twin
that returns the bare value under a suffixed name such as `_total` or
`_name`. Such a twin hides the point where a caller drops the report, and
it goes stale as every caller reaches for the unchecked name instead.

## Consuming

```cpp
auto r = tau_api::get_formula("x = 0");
if (!r) { std::cerr << r.report(); return; }
tref fm = *r;                                  // or r.value()
```

`if (r)` / `has_value()` — succeeded · `*r` / `value()` — the value ·
`report()` — the report, on success too.

A null pointer is a legitimate value for a pointer-typed `result<T>`, for
example `result<tref>`. The container never turns a null pointer into an
error. A producer that treats a null result as failure reports that error
itself, with `error()` on the same result before it returns.

## Propagating

`TAU_TRY` merges the child report into the local `r` and returns early on
failure:

```cpp
result<tref> normalize_input(const std::string& s) {
    result<tref> r;
    TAU_TRY(auto fm, tau_api::get_formula(s));
    return r.with_assert_check_value(normalize<node>(fm));
}
```

`TAU_TRY` merges the report of every child into `r`, on the success path as
well as the failure path. So the function must end with
`return r.with_value(...)` (or another `with_*` form), never with a freshly
constructed `result<T>{...}`. A fresh result discards everything `TAU_TRY`
already merged into `r`.

It is a statement, not an expression — never the unbraced body of an `if`, and
it belongs in the same block as any `scope_guard` it should close.
`TAU_TRY_OR(decl, expr, code, msg)` handles a child returning neither value nor
error.

`TAU_TRY(decl, expr)` takes two macro arguments. A comma inside angle
brackets splits the macro, because the preprocessor does not parse
templates. Wrap such an expression in parentheses:

```cpp
TAU_TRY(auto ok, (bdd<B, o>::get_one_zero(b, m)));
```

## Returning in one statement

`with_value` / `with_error` set and return. The `with_assert_check_*` forms add
a `DBG` well-formedness assert — use them only where that assert already existed
on that path; an error path never needs one, since `error()` enforces the
invariant itself. All four return `result&&` and are terminal.

```cpp
if (!e) return r.with_error(code::parse_error, "Failed to parse term");
return r.with_assert_check_value(e);
```

## Codes

`parse_error` malformed input · `invalid_argument` well-formed but rejected ·
`internal_error` broken engine invariant · `unsat` · `solver_error` ·
`invalid_state` a step that stopped: it needs an input value (none was given,
the input ended, or a value did not read), or it paused because the
specification does not continue by itself.

Test with `report_has_code(r.report(), code::unsat)`, or
`step_awaiting_input(r.report())` for that last one. Note a verdict can now be
absent: `unsat("not a formula")` has no value where it used to answer `true`.

**A step without a value is not always a failure.** `api::step()` gives no
value and a `code::invalid_state` error when it stops for input and, with
`interactive` on (the default), when it pauses because the specification does
not continue by itself (`messages::auto_continue_is_false`). The paused step
has run: the interpreter wrote its outputs and moved to the next time point.
`step(i, inputs, false)` and `step_noninteractive(i)` never pause, and give
those outputs. Tell a stop from a failure with `step_awaiting_input`, and keep
the pause out of a print with `hide_step_pause`:

```cpp
auto r = tau_api::step(interp);
if (!r) {
    if (!step_awaiting_input(r.report())) { /* a failure: print it, end the run */ }
    else hide_step_pause(r.report());      // a stop: ask for input, or go on
}
```

This is what the REPL's `continue_running` branches on. `main.cpp` has no step
loop of its own: it calls `api::run`.

**No value and no error means what the producer says it means.** A
`result<T>` carries three states:

- a value and no error means success
- an error in the report means a genuine failure
- no value and no error means a decline where the contract of the producer
  allows one (`unify` of two type ids, `src/ba_types.h`, on a conflict), and
  a malformed result everywhere else: `take_or_error` and `TAU_TRY_OR` turn it
  into the error they are given, `code::internal_error` in the `api`

**Prefer a default-constructed `result<T>` over `result<std::optional<T>>`**
for a decline: wrapping an optional inside a result duplicates the third
state. Keep the optional only where a caller must tell "no value" apart from a
report-free decline, as the descriptor members listed in
`docs/adding_base_bas.md` do.

## A report with no channel

Some signatures cannot carry a report. Real contracts in this codebase
include:

- a hash function that a `noexcept` constructor calls
- a `std::ostream&` stream operator
- a log macro that expands inside a stream chain
- a mandatory `ba_descriptor` member with a fixed return type
- a `tref f(tref)` rewrite hook
- a traversal callback with a fixed shape
- a Boolean operator, which is total

A report is never dropped there. It goes to the pending report of
`src/tau_diagnostics.h`, which waits for the next operation boundary:

```cpp
auto width = get_bv_width<node>(type_id);
if (!width.has_value()) return note_pending_failure(std::move(width)), symbol;
```

`note_pending_failure` appends the report of a failed result,
`note_pending_report` a report built by hand. Append on the failure path
only: a hook runs on every node creation, and its success path must not pay
for a report nobody made. `with_budget` (`src/tau_memory_budget.h`), which
the `api` functions that parse, rewrite, decide or step run inside (not the
setters, the queries such as `to_str` or `released`, `reset` or `bit_spec`),
drains the pending report into the result of the outermost call, demoted to
warnings when that result has a value; the REPL evaluator prints what is left
after each command.

A caller that only needs a name for a printer or a log line asks for one
that cannot fail (`ba_types::name_or_invalid`) instead of discarding the
report of `name`: a report that is never created is not lost.

Where the fallback is by definition (a Boolean operator is total, a hook
may decline, a predicate answers false for an invalid id) say so in a
one-line comment, and still note the report. A fallback must never produce
a silently wrong answer: when the only one available would change the
meaning of the result, change the signature instead.

## Measuring and counting

Scopes nest; a `scope_guard` closes on destruction, LIFO.

```cpp
{
    auto g = r.open("normalize");          // info_micros, auto-timed
    r.report().count("rewrites", n);       // info_count
    r.report().kb("peak", peak_kb);        // info_kb
}                                          // dtor records elapsed µs
```

| call | records |
|---|---|
| `open(name)` | timed scope, µs on close |
| `open(name, tag, value)` | scope tagged otherwise, value untouched |
| `open_if(enable, …)` | same, or a no-op guard when false |
| `measure(name, f)` | runs `f` in a timed scope, closed before returning |
| `step(enable, name, f)` | `measure`, conditional |
| `report().count(name, v)` / `report().kb(name, v)` | a counter / a size in KiB; members of `report`, not of `result` |

`measure` returns what `f` returns, so it wraps an expression in place:

```cpp
auto fm = r.measure("parse", [&]{ return parse(src); });
```

Gate anything whose accounting costs more than it is worth behind
`open_if`/`step` — `rule_counting` does this for per-rule counts, which cost a
map lookup per rewrite.

Read back via `report().nodes()`: each node has `tag`, `key`, `parent`, `value`,
so the scope tree is walkable. `report::print(os)` renders it; the REPL's
`print_benchmarks` does just that.

## Python

```python
r = tau.step(interp, inputs)
if not r:
    print(r.report.errors)             # also .warnings .infos .codes .code_names
    if r.report.awaiting_input: ...
    raise SystemExit(1)
out = r.value                          # or r.unwrap() to raise instead
```

Every fallible call in the Python binding returns one `tau.result`: `get_interpreter`, `get_inputs_for_step`, `step`, `sat`, `unsat`, `valid`, `realizable` (alias `is_realizable`), `unrealizable`, `unsat_core`, `apply_preferences`, `set_option`, `get_option`, `set_severity`, `set_ltl_propositions`, and the interpreter's `reset`, `current_state`, `accumulator_state`, `can_extend`, `preview`, `admissible_outputs` and `update`.
Each result carries `.value`, `.report`, `__bool__`, and `unwrap()`.
Such a call reports its own failure in the result and does not raise it.
The binding raises a RuntimeError in four places: from an engine call once the engine failed to initialize at import (`init_report()` says why), from a call that has no result on a released interpreter, from `file_input_stream.make` and `file_output_stream.make` on a file they cannot open, and from `unwrap()`.
An exception carries one string, so it drops the warnings, the infos, and the timing scopes that a report holds.

`.value` is whatever the call produced, already converted to Python, and `None` when the call produced no value.
It owns its data, so an interpreter taken out of a result stays valid after the caller drops the result.
Nanobind erases the type on purpose.
It binds concrete types, so a per-`T` result class would need one new Python class for each result-returning method.

`update` puts the real verdict of the interpreter in `.value`: True when the interpreter accepts the revision, False when it rejects the revision.
A revision that changes the type of a stream or a depth-zero constant of the running spec yields a type error and `.value` is None.
Constants in values nested inside the revision have their own types.
`sat`, `unsat`, `valid`, `realizable` and `unrealizable` return no value when the spec does not parse or the backend gives no verdict.
`unsat_core` returns conflicting conjuncts in source order after the start at
step 0. For example, `always (A && B)` contributes `always A` and `always B`.
The list is subset-minimal if every deletion check gives a verdict.
An undecided check keeps the conjunct and adds a warning to the report.
The list is empty when there is no conflict. If the whole specification
gets no verdict, `.value` is `None`.

`unwrap()` raises a RuntimeError with the report instead of returning a falsy result.
A consumer that wants a bare value writes that wrapper itself.
