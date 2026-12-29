# Messages: what an error, a warning or a hint owes its reader

Code: `src/tau_diagnostics.h` (the shared texts, `prepare_for_print`),
`src/parse_error_hint.h` (hints of a syntax error), `src/typed_line_note.h` (a line taken
for something else than was meant), `constant_form` of each algebra. Tests:
`tests/repl/commands/test_repl-refusal_advice.cmake`.

```
tau> sat G [t > 0] -> o1[t] = o1[t-1]
Specification is too open. Time t occurs outside a temporal operator. Write G (...) around
the formula or use an absolute step. Here `G` ends before the `->`: `G (... -> ...)` covers
both sides (value=o1[t])
```

A reader of a message knows afterwards **what to write instead**. Everything below follows
from that.

1. **One fault, one message.** A layer that only passes an error on adds nothing the user
   can use. Its line is for the callers of the API; it goes into the list of
   `hide_consequences`, and the REPL and `tau FILE` leave it out when the cause is there.
2. **Name the place and the thing**: the value refused, the variable, the option, the
   member; of a limit its option and its value (`time-limit, 3 s`), which can come from a
   script or the environment. The user's own text, not a name the engine made up, and never
   a function of the source. An *internal* error may name one: it is a report for the
   developers.
3. **Say what would be right.** What the place takes ("a number from 0 to 15"), the names
   there are (`expected=...`), or the line to type. What a type takes is known to its
   algebra only, so the algebra says it (`constant_form`), not the core. Where the line
   to type means something else than the refused one, the message says so: `<:x>` in place
   of `ex x` around a temporal operator is one value chosen before the first step, and can
   get the opposite answer.
4. **Type the advice.** Every advice is a test: the slip, then what the message says, then
   the answer of that. Advice that fails when typed is worse than none.
5. **Sure, or silent.** A hint that guesses says so ("did you mean"), and is left out where
   the text can mean something else (`live_text::sure`). A wrong hint costs more time than
   a bare syntax error. Two things go before every guess: the names the line makes its own
   (`own_names`: the `t` of `ex t`, a function called `implies`), and an operand that is
   missing where the parser stopped.
6. **No slip without a word.** Tau takes `satt x = 0` for a formula, rightly: it is one. A
   line that is probably meant otherwise is still done as written, with one line about it.
   A name that no call finds gets such a line where it is defined: `max(x, y)` is the
   builtin operation whatever is defined.
7. **Say it once.** At the first refused input of a run, not at each; what the engine did
   (fixpoints, timings) only with the option `benchmarks`. A line that always comes is
   not read, and the one beside it is not read either.
8. **Short.** One sentence for the fault and one for the way out. The rest goes into the
   README, and `help COMMAND` leads there.
9. **No answer depends on a message.** `T` and `F` are the same with every message off.
   A hint is computed from the typed text after the decision to refuse, never before.
10. **A refusal is no failure of the user.** Where Tau cannot decide something yet, it says
    that this is a gap, and what form it can decide.

## What others do, and what was taken

Elm prints the type expected beside the type found and gave up follow-on errors: rules 1
and 3. The Rust compiler keeps the error apart from the help, and marks each suggestion as
one that surely applies or one that may not: rules 5 and 8, and the reason a hint is a line
of its own (`hint: ...`). Its tests apply the sure suggestions and compile the result
(`run-rustfix`): rule 4, which costs little in a language of one-line commands.

Not taken: long explanations in the message itself (Elm), since a session reads the same
message many times; error numbers with a page each (Rust `E0308`), since `help` and the
README are searched by the words of the message; and correcting the input by itself, since
the corrected formula would be another one than the user believes to have asked.

## What has to stay true

- A console line that names a stream and step gives a value. Even `q` there
  gets the type's diagnostic if it cannot be read. The REPL handles commands
  before handing the value to the run. A file run checks only bare answers
  at its own prompt.

- `hide_consequences` hides an error only when an error that is no consequence comes before
  it in the same report. An error of that kind alone is shown. The reason of
  `formula_has_semantic_error` is a warning, since the check that finds it answers a
  question and does not fail.
- A text that a message shares with a test or with a second place is a constant of
  `messages::`. A changed text changes in one place.
- A decision names all free elements and functions together, once each. For a
  single function give its type in the suggested quantifier, or, for a plain
  call, say how to define the function as well. A quantifier around a call
  cannot bind a name in its definition. For an undefined call there, advise
  defining the function.
- `typed_text_now` holds the line only while a command reads it. A caller of the library has
  no line, and gets the message without the part that quotes it.
- A type conflict names the occurrence that brought the two requirements
  together. For an operator this includes the argument or value position.
  A family still awaiting its parameter stays visible in the offending text.
- A type name gets the same spelling advice whether it failed in an
  annotation or in a comparison. For an unreadable constant the algebra's
  report follows the failed reading. A hint about a nested semantic
  operator comes last and uses the parser's set of formula connectives.
- If a comparison requires both a Boolean operation and a point type,
  explain which operations the point type admits even when unification
  stops before the check of the typed tree. A plain equality of points
  imposes no such requirement.

## What the parser can tell a hint

The REPL and the API pass the first unread byte to `classify_parse_error`.
The token ending there can still be incomplete. In `x <= y` the `=`
continues a comparison. In `x == y` it suggests a spelling mistake.
Keep the line breaks of the source for positions even when a constant
such as `<:c>` spans two lines and is masked for the spelling check.

To try replacing operand guesses, first ask the generated parser for
`sat (x = )` and `sat (x = 0 && )`. Require a test to fail when only the
offset is passed. Then inspect the expected productions in
`parse_error.expv` and their `bktrk` paths at that byte. Can they identify
a term in the first case and a formula in the second? Keep `sat (x == 0)`
as a control for spelling. A text without a stop still needs its own checks.

## Known to be missing

- Bound variables are printed as `b1`, `b2` in some messages, not as they were typed.
- Some reasons of an UNKNOWN speak of the engine ("the strategy loses against the data"):
  no form is known that the user could write instead.
- The place is given as line and column for syntax errors only; other errors name the
  formula.
