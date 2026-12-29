# Generated programs

Code: `src/program_main.h`, `src/program_main.cpp`, `src/run_to_end.h`, `src/own_stack.h`, `src/tau_compile.*`,
`src/cpp_codegen.*`, `src/codegen_strategy.h`, `src/table_step_provider.*`,
`src/boolean_algebras/<id>/<id>_codegen.tmpl.h`. The user's view is in the README,
[Generate and compile a spec](../../README.md#generate-and-compile-a-spec-tau-gen-tau-codegen-tau-compile).

## What it does

`tau gen` writes a specification as a C++ program and `tau compile` builds it. The
program does what `run` does with the specification, for every type and every
construct `run` accepts. `always o1[t]:bv[8] = i1[t]:bv[8]` becomes

```cpp
#include "program_main.h"
...
int main(int argc, char** argv) {
	return program::run_spec(argc, argv, spec());
}
```

There are two programs:

- `run_spec` holds the text of the specification and executes it as `run` does, solving
  each step.
- `run_table` holds the states, edges, atoms and output values of a finite
  machine. A table for `run` uses its choice of output for each case
  (`as_a_run`). When the atoms leave only one value the table can hold
  it directly. Otherwise the program solves the atoms at each step.
  Playing a table requires no further synthesis. A nonempty
  `TAU_OUTPUT_PREFER` switches to the embedded specification, which can
  require `ltlsynt` or fail if `run` cannot build a program.

`compile_spec` normally uses the specification for a run that revises
through `u` or reads `this`, and for machines above `compile-max-table-edges`
(400 by default). When only the verdict game supplies a machine, a
positive limit permits it at any size. Zero disables tables.
`compile_spec` reports why it chose the specification when a strategy has no
single machine to write or the table cannot hold a constant. A move with several
named sets to choose from takes the same set as `run` before the generator
writes the table.

## Why it is done this way

**A program is data.** Everything a program does is a function of the library,
compiled once with it. `main.cpp` holds what differs between two programs, and
`program_main.h` declares only plain structures and functions. Including
`tau.h` would make the compiler read the engine headers for every
program even with `extern` template declarations.

So `program_main.h` must include no other header of tau. The case
`gen_verb-program_includes_no_engine` checks the program, and a program that needs a new
operation gets a function in `program_main.h`, not a header.

**The program is linked without link time optimization.** An archive built with gcc
carries the data for it, and gcc's linker uses them unasked: it would compile the engine
again for each program. The project that `tau gen` writes says `-fno-lto`. An archive
that holds nothing but such data (AppleClang under `TAU_LTO`, which refuses
`-ffat-lto-objects`) leaves no choice, and there the link compiles the engine.

**Each guard cube gives one table edge.** A move of the data game already
has one cube. A Spot label can give several, all counted toward the limit.
`table_layout` orders the inputs, step guards and flag outputs once. When
two flags test the same bit against zero and one, either test can supply
the bit for both slots. The executable stores the edges in one numeric
array because optimizing one statement per edge takes superlinear time.

For each state the program keeps the output values, the templates (the
equations solved at a step for an output that depends on that step's inputs)
and their counter bits in separate rows, each ending at its last edge with a
value or a template. Choosing the inputs and playing treat the rest as empty.
A template always has its counter bit, since the two are read together
(`program_main.cpp`).
In the data game, the same nonzero input slots tell the interpreter which
inputs to request and which guard atoms to evaluate.

**The library class plays a fixed table in place.** The executable reads its
variable-length records once to set up the interpreter, including atoms that need
solving. The standalone class needs only the flags and the numbers of its witness
values. Its fixed-width records let `step()` go straight to a row without building
vectors. A revisable class keeps the vectors that `strategy()` exposes and
`revise()` replaces.

The fixed table groups each state's edges by a prefix of input and step bits
that every edge tests. The first bit has weight one. The index stops before a
free slot and before another bit would cost more rows than there are edges.
Within each row the edges keep their original order. The same comparison as for
a revision picks the first match on the remaining slots. With exactly one edge
per valuation the key itself selects the edge.

Each distinct pair of output and expression has one number. It selects the
output member and, after first use, the address of the value. Only the first
use needs the switch that builds the value. The local static builds it once
and the atomic pointer makes it available to other instances of the class.

**A term is built, not parsed.** An atom reaches the program as calls of the tree
builders. Its text could read differently there: the types were inferred over the whole
specification, and definitions and options change what a text means.

**A constant travels as a text of its own algebra.** The algebra that owns a type writes
a constant (`codegen_constant_text`) and reads it back (`codegen_constant`): the bits of
a bitvector as a number, a rational as `p/q`, an sbf element as the variables of its BDD,
by name and in its order, and its nodes. (In another order the same element can take
exponentially more nodes, and a new process orders variables as it meets them.) This is not the language's notation, whose reading depends on
options, and it is short where that is long: the parity of 20 variables has 40 nodes and
half a million clauses. The generator reads every text back and compares, so a mistake
of an algebra is an error of `tau gen` and never a wrong value of a program.

Where the notation is exact and no option changes its reading, it can be the text, as for
qint.

**An algebra may decline.** Without the two functions, or for a constant they do not
write, the machine cannot be written. When `run` has a program, the
artifact solves each step. When only the game of the verdict has a
strategy, generation fails. The hsb algebra declines because its elements are formulas
that are equal when they are the same tree, and options decide how a formula folds, so a
text could read back as another tree of the same set.

## What has to stay true

- When `run` supplies the strategy, the default generated program must
  ask for the same inputs, print the same outputs and end with the same
  exit code. Code 2 is specific to a program that does not fit the library.
- Both run on the same stack (`own_stack.h`, and on Windows the size the link gives), since
  the stack bounds how deeply nested a specification can be read.
- Both build their program from the same normal form (`normalizer_keeping_parts`). Two
  normal forms of a specification are equivalent, but what it leaves open could be played
  in two ways.
- A table holds the depth-zero constants with the values `run` chose from the
  specification as written. They are in the machine already and the program
  shows them as `run` does. Inputs and outputs of type `tau` retain the
  constant symbols of the specifications they carry. When `run`
  gave one no value, because no part of the specification reads it, the program solves each
  step. When `run` builds no program and the table is that of the deciding game,
  `gen` names the chosen values in a warning and the program does not show them.
- A step solves the atoms `run` solves, all together and in the same order. Each choice they
  leave open can depend on all of them, on `output-prefer` and on what was chosen before:
  `o1[t] != i1[t]` alone and beside `o2[t] & {12} = {4}` gave two values of o1. So a program
  that holds the values of some outputs and solves for the others is not the run.
- A specification that names the input `this` reads itself, and only the solving program has
  the specification.
- A program with the machine `run` plays opens the streams `run` opens, also one no atom of
  the machine reads: its file has to be there, its name widens the prompts, and the members
  of a tuple are printed as one.
- A value of type tau is read in a session that has read the specification. Its text can
  name a stream the table does not play: one of another direction than its name says
  (`i7:bv[1] := out console.`), one whose constraint normalization dropped, a member of a
  tuple. `{always i7[t] = 0}` is 0 for an input `i7` and not for an output. So a table with
  an input of type tau reads the specification at its start, and no other table does. A step
  reads by the streams of its run alone (`run_session_scope`), so the run of the table gets
  all of them, after it has opened its own.
- A program says about the specification what `run` says before its first step. The solving
  program reads the specification and says it; a table has the lines from the generator
  (`table::warnings`), which reads the specification as `run` does.
- `run` asks nobody whether to go on before the last fixed step the specification names. The
  atoms of a machine read the step played and name none, so the generator gives the table
  that step.
- The type ids in a program are those of the process that generated it.
  `table::types` lists the registry in order, and the program registers the types in that
  order before it builds a term. A library that gives a type another id is refused at the
  start.
- A program leaves without running static destructors: the caches of the pack have no safe
  order of destruction across units.

## What is missing

- `hsb`, `tau` and `nlang` write no constants. `str` writes single strings.
  The `qint` descriptor refuses text longer than half
  `parse_tree_min_max_depth` (5,000 characters) so the program can parse
  it on the smallest supported stack.
- The variables of sbf get their order from the first constant that names them. A later
  constant that suits another order can take many more nodes in the program than in the
  process that wrote it.
- A step runs through the interpreter also where every type fits a machine word and the
  step could be a few instructions.
