# Strings: the type `str`

Code: `src/boolean_algebras/str/` (the values in `str_value.h`, elimination in
`str_qe.tmpl.h`, models in `str_solver.tmpl.h`), the equality codes of
`src/ltl_aba_data_game.tmpl.h`, `equality_points` in `src/tau_tree_queries.tmpl.h`. The
user's view is in the README, [`str`](../../README.md#str--strings-compared-for-equality).

## What it does

A value is a string of bytes, and `=` and `!=` are the only things to ask of it.

```
sat { "yes" }:str != { "no" }:str                         T
valid ex x:str (x != <:a>:str && x != <:b>:str)            T     there is always another string
solve x:str != y:str                                       x := { "" }:str, y := { #x00 }:str
realizable always o1[t]:str != i1[t]:str                  T
realizable always o1[t]:str = i1[t+1]:str                  F     nobody knows the next input
```

Names, keys, prompts and replies are such values: a program keeps them, passes them on,
compares them, and picks another one when it has to. `examples/ask_check_again` is a
program that decides what to ask a language model next, with the text of every prompt and
every reply a `str`.

## Why equality only

**The theory is pure equality over infinitely many elements, each with a name.** It has
quantifier elimination, and over the literals of one specification it is
ω-categorical: a tuple of strings has finitely many types, which literal each of them is
and which are equal. So every question Tau asks stays decidable, and `realizable` too,
with strings kept from step to step.

**Most operations that build or measure strings lose that.** With concatenation, with a
function that fills a template and gives a string back, or with "is longer than" or "begins
with" between two strings, whether a program exists is undecidable already for one step of
lookback. A test
against a fixed text, "begins with `a`", would lose nothing, since it only cuts the strings
into finitely many parts. It is a test like those of the next paragraph and goes the same way.

**So what looks inside a string stays outside and hands in the answer.** Whether a reply is
a number, which language a text is in, whether a signature fits: an ordinary function
computes it and gives it to the specification on an input of type `bv[1]`. The
specification decides with that bit, and what is proved holds whatever the function says.
For the reason above a prompt is a record, the name of a template and the strings that fill
it, and the host puts them together.

**It follows that a text cannot give orders.** A program over `str` meets a string only by
asking whether it equals another one. Replace the strings of a run by others with the same
equalities among them and with the literals, and the program does the same, up to the
strings it makes up itself (below). Nothing that stands in a reply can change what happens
next, except by being equal to a string the specification names, the program holds, or the
program would make up: then it makes up the next one. That is said of the program. A
language model that is given a reply inside its next prompt does read it, so what a reply
does there is between the template and the model.

## What a value is

**Bytes, not characters.** Two spellings of one character are different strings, and a key
or a digest that is no text is a string too. Unicode has several equivalences, and a type
that used one of them would call strings equal that a program outside tells apart. A host
that wants them equal brings them to one form before they enter.

**A literal needs its quotes.** `{ abc }:str` is refused, and the message gives both things
it can mean: the text, `{ "abc" }:str`, and a constant whose value is open, `<:abc>:str`.
In `qlt` the bare name is the second, in a language with strings a reader expects the
first; a specification that reads as one and means the other is wrong without a sign.

**A backslash is a backslash.** Only the quote needs a way to be written, and it is written
twice. A path or a regular expression can then be pasted. What cannot be typed is written
by its bytes, `{ #x0a }:str`; a line of a stream with a control character inside the
quotes is refused with that spelling. A value prints as text when it is UTF-8 without control characters and by its
bytes otherwise, so an output is one line and reads back as the same value.

**No order is offered**, although one is used inside (below). `<` on strings would be an
order that depends on the encoding, and a specification that used it would no longer be
ω-categorical: between `a` and `b` lie infinitely many strings and between `a` and
`a\0` none.

## Which string a program gives

A specification can leave a string open: `always o1[t] != i1[t]`. Equality offers an output
two things only, to be a string it is compared with or to be none of them. The program takes
the second where it may. At each step the outputs get their strings one after the other, by
name, a shorter name first. **Beside an output** stand the strings that the comparisons of
the specification tie it to, directly or through other streams: the literals, the inputs
the step asks for, and what those streams held as many steps back as the specification reads
them. The literals stand there at every step, also where a condition such as `[t > 0]`
switches the comparison off: `always ([t > 0] -> o1[t] != { "" })` begins with `#x00`. A
constant `<:c>` counts as the literal that is its value; a run chooses that value before its
first step when nobody gave one. Another output of the same step does not stand there: it is
in the way only where the specification forbids the two to agree.

1. **It makes a string up, if one that does not stand beside the output is allowed**: the
   first of the empty string, `#x00`, `#x01` and so on, a shorter string before a longer one,
   strings of one length by their bytes. So `always ([t > 0] -> o1[t] != o1[t-1])` runs as
   `""`, `#x00`, `""`, and `always o1[t] != o2[t]` gives `o1` the empty string and `o2`
   `#x00`. From the third on it also passes over the strings that the specification names, or
   the program still holds, without comparing them with this output. The first two are given
   even if an unrelated stream holds them.
2. **Else it gives a copy, the first that is allowed**: of a literal, the least first; of an
   input of the step; of an earlier value, the latest first for each stream; of an output of
   the step that has its string already. Streams of one kind go by name.

**Among streams a copy goes by its place, not by its text.** For
`always (o1[t] = i1[t] || o1[t] = i2[t])` the program takes `i1`, also when `i2` is shorter or
empty. If it took the least of the two, whoever writes a reply could have it chosen by making
it short.

**A string is allowed or not whatever place it was found at**, so an input has one way to be
chosen before its turn: to equal a string that stands earlier in the order. If the same
specification compares `i1[t]` with `{ "yes" }`, that literal stands beside `o1` and is tried
first; it is allowed as soon as `i2` says `yes`, and `o1` is `yes` although `i1` says `no`.
The writer of `i2` gets no text through that the specification did not allow from `i2`. Where
one of the two must win, the specification has to say so; a choice it leaves open is nothing
to rely on. Literals stand first because they are the author's: `always (o1[t] = { "none" }
|| o1[t] = i1[t])` gives `none`, and not a text from outside that nothing asks for. Among
themselves they go by their text, also those that an update writes (below).

**A text from outside gets into an output only as such a copy.** The first two strings that
are made up are the same in every program, and the later ones pass over what the program
holds: "some other string" must not turn out to be a text that came in on a stream the output
has nothing to do with.

An output does not avoid the other outputs of its step unless the specification says so:
`always (o1[t] != i1[t] && o2[t] != i1[t])` gives both the same string. The comparisons are
those of the specification as Tau keeps it, simplified: after `o1[t] = { "a" }` the condition
`o2[t] != o1[t]` is kept as `o2[t] != { "a" }`. And once nothing is left to ask, as after the
step that fulfils `sometimes o1[t] = { "a" }` when no other statement stands beside it, nothing
stands beside an output any more, and it is the empty string. When a goal such as `sometimes` is
met is the game's choice; the rule only says with which string.

The rule stands in the code twice, because a specification of `always` statements runs
without a game, and so does the program compiled from it: `choose_points` in
`src/interpreter.tmpl.h` tries the strings on the formula of the step, `pick_outputs` in
`src/ltl_aba_data_game.tmpl.h` the codes on the moves of the game, which every other
specification has. The two can give different strings, both allowed by the specification:

- Where a goal has to be reached (`sometimes`), the game may allow less at a step than the
  formula does, and then a copy is given that the formula alone would not have forced.
- More stands beside an output in a game: an input that only a later step needs and that
  the game asks for now, and what fills a place that has no value yet, a step before the
  first one, a stream that an update brings, an input that no step has read, a step named
  by its number (`i1[2]`) that is still to come. So `#x00` may be made up where a run
  without a game makes up `""`.
- A table of moves, which a compiled game is and most runs of a game use, keeps only the
  earlier values that the moves read. From the third made-up string on it may pass over
  fewer strings than a game played step by step.
- Among copies of steps named by their number the game takes the first that the
  specification names, not the first by name.
- A specification whose statements share no output is played as several games, and the
  strings of one do not stand beside the outputs of another.
- Where the strings have no codes in the game, it is played on formulas, and the first move
  the solver finds is taken. Then a compared string may be copied that no move forces.

**After an accepted update another string can be given**, again one that is allowed. The update
writes texts of the run into the specification, and there they are literals, which go by
their text and are tried first:

- what a step named by its number held. In `always (o1[t] = i1[0] || o1[t] = i2[0])` the
  shorter of the two is given after any update. A text kept on a stream of the program,
  `[t = 0] -> kept[t] = i1[t]` and `[t > 0] -> kept[t] = kept[t-1]`, stays a value for every
  step after the first one of the update;
- what the steps before the update held, where its first steps are written out one by one.
  That form is tried for a continuation that reads back, when it was refused as it stands or
  the run has no value of an input it reads. If it is accepted, the texts that the first step
  reads from `i1[t-1]` and `i2[t-1]` are literals too.

A comparison of two steps named by number is kept in a form that holds at every step, so its
text stands beside the output from then on. Whoever must not be able to have a text chosen has
to be excluded by the specification, not by the order of this page.

The shorter string first keeps what is made up short: there are 256 strings of one byte before
the first of two. The alphabetical order would give `""`, `#x00`, `#x0000`, `#x000000` and so
on, one byte longer for each string that is held. The choice reads the values present
and nothing else, no table of strings met so far, so a clone and a restored checkpoint
choose the same. A string that is made up is **not a secret**: anybody can compute it.

The alternative was to refuse such a specification. But `o1[t] != i1[t]` is a reasonable
thing to ask for a name that differs from another, and refusing would make `realizable`
answer about something else than the formula. A string that is not acceptable is excluded
in the specification.

## How it is put together

- **Under the values lies a Boolean algebra**, the finite sets of strings and their
  complements (`str_ba`); a value is a set of one string. The type is no Boolean algebra
  to its user: the type check refuses `&`, `|`, `'`, `^`. But parts of the engine combine
  constants on the way to an answer, and with a real algebra below each such step is right.
  `qlt` does the same with unions of intervals.
- **The typed 0 and 1 of the engine are the strings `""` and `#x00`.** They are what an
  output takes when nothing constrains it, and codes 0 and 1 of the game. A user cannot
  write them: a bare `0` beside a string is refused.
- **Quantifiers go by test points.** `ex x φ` holds when φ holds for a term it compares x
  with, or for a string different from all of them. The second case always has a witness,
  so nothing is left standing and no solver is called.
- **The game codes a string by a number.** The strings the comparisons name have a code
  each, and a value that is none of them takes one of the codes after these; two values
  are equal exactly when their codes are. With n values in the window and m named strings
  n + m codes are enough, so the bits grow with the logarithm of both and not with the
  length of a string.
- **A constant without a value** (`<:c>:str`) is tried at each string the formula names and
  at one it does not name. All the strings it does not name give the same answer. Several
  constants get their values one after the other, and the values given count as named: so
  `<:c> != <:d>` has an answer.

## What must stay true

- Two strings that no constant of a formula names must be interchangeable everywhere. Any
  step that looks at the bytes of such a value to decide something, other than which string is
  made up, breaks it.
- A place that asks a type for its order must ask whether there is one
  (`pack_type_is_equality_only`). `str` has a `witness_order` only so that choices do not
  depend on the order in which constants were made.
- A literal is read in five places before the type sees it: the grammar (the last rules of
  `parser/tau.tgf`), the split of a constant from its type, the classification of a brace
  body and the hints for syntax errors, these three by `brace_group_end` in
  `src/tau_brace_body.h`, whose `quoted_text_end` also tells the end of a statement from a
  dot in a string. All of them take a quoted text that a pair of braces begins with
  as one piece, so that a brace in it is text, and every other quote as a character: a
  constant of another type may hold a single one, `{ 5" pipe }:nlang`, though not begin with
  it, and if quotes were paired everywhere, two such constants on one line would be read as one.
- A split of a program set may test a string stream. Its sample points come
  from the same fresh string operation as a model of an inequality. The
  printed comparison can then be read in another session
  (`tests/repl/check_string_split.cmake`).
- Expected answers come from `tests/string_oracle`, which enumerates: a formula with c
  literals and at most q quantifiers inside one another, its open names counted with them,
  has the same truth over c + q strings as over all. For runs it takes programs whose
  outputs the inputs determine, on texts that look like syntax, and programs that leave
  their outputs a choice, with and without a goal, where it applies the rule above to all
  the strings a step allows. Change the generator, not
  the files it writes. `play_example.py` there plays `examples/ask_check_again` through every state
  it can reach and confirms the answers written beside it.

## Known gaps

- Where a constant without a value is compared with a stream in a game, no stream of the type
  has a code if one of them is also compared with another stream or with an earlier value:
  `always (o1[t] != <:c> && ([t > 0] -> o1[t] != o1[t-1]))` beside a goal. The general regions
  decide such a program or answer that they cannot.
- Quantifiers over functions of strings are refused.
