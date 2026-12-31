# Which past can an update read?

[The judge](judge.py) tries one-bit infinite runs without Tau. Each column ends on the step offering the update. For example, `o1=010 'i2=1?0' o9=..1 --keep 2` means the first row has expired, the middle input was unread and only the last row had an `o9`.

| Earlier sample | What the judge varies |
| --- | --- |
| Never existed (`.` or absent) | One truth per written comparison and evaluation date, shared on revisits. |
| Played and dropped | One bit per stream and date, shared by every read. |
| Unread input (`?`, Python `None`) | One shared bit too. A single program must work for all assignments. |
| Kept | The actual bit, including one forced by an earlier update. |

For each unread past the judge varies missing comparisons and dropped bits **on the same trace** ([Lookback initialization](../../README.md#lookback-initialization)). Any change to the whole formula's truth means refusal. Otherwise one program must choose a common output after seeing today's input. Goals can be met on different dates. A second offer reads the step actually forced by the first.

[Generate](generate.py) with `--unread` for [80 suite cases](../repl/regressions/updates_unread.txt) (seed 29122026) or `--questions` to write 280 separate cases (653701) to `questions.txt`, which is not kept here. Each of 20 families splits evenly. Plain `--check` covers both suite files including [the original 100](../repl/regressions/updates_unplayed.txt). [Self-checks](test_judge.py) use 104 named prompts and four deliberately wrong rules.

An input nobody read refuses an update only where no output fits every value. `G (o2[t+1] = 0 || i2[t-1] = 1)` can always write zero. `G (o2[t] = 1 <-> i2[t-1] = 1)` cannot answer both values of the unread row.

A past operator begins at step 0 of the update, so it depends on no played step. The families named `from_step_0` ask this. Each question in them would be answered by the played steps if the operator saw them (`SeesPlayed`), so a program that lets it look there fails some of them.

The draws cover clocks, fixed and shifted reads, stars, bit quantifiers, goals, `O/H/S`, partial reads, short retention and a second offer. They skip nested future operators, general program unions, and cases where reading only the steps kept leaves the start of a truncated past decisive or the same sample is both expired and unread.

[look_back.py](look_back.py) draws rules that look back by other numbers of steps and one to three updates over them ([40 suite cases](../repl/regressions/updates_look_back.txt), seed 540). Its judge knows no formula: at each step it tries every value of every output. The newest rule has to hold, and an older one goes on wherever some value left meets it too.

## Comparing two offers

[compared.py](compared.py) writes [168 questions](../repl/regressions/compared_judged.txt).
From the repository root, run `python3 -B tests/update_oracle/compared.py` to regenerate
them, or add `--check` to check the file without writing it. The default seed is
30122026. Each adjacent pair exchanges the operands. For a difference the
complement travels with its operand. For inclusion the judge asks both directions.

The run reads offers on the console. The file for `i2` gives it rows to skip.
The judge never uses their contents. It tries both bits independently at each
of one to three unread dates. Within a date the same bit supplies both sets,
including a call of `lit`. The clock under `O`, `H` and `S` asks for the first
rows of the run. The operator begins with the offer and does not see them, also
where it stands in a quotation of the running rule (`recall()`). A late fixed
read of an expired output varies one bit for the date.
All of this is for taking an offer.

**Why three letters suffice.** Once a past is fixed, each statement tests
`o1` at local step 0, at step 1, or at every step. In the last case the same
test applies at every date. Keep the first three bits of an infinite output.
If all three agree and a different bit ever occurs, put it third. Conversely,
every triple can continue by repeating its last bit. These two operations
preserve the truth of every statement on the trace.

A program can produce several such words on different inputs. Every nonempty
subset of the eight words occurs, since a program can select any of its
words by three unused input bits at step zero. This uses the
[fixed universe of programs](../../README.md#values-of-type-tau). The judge
therefore counts 255 classes. A program meets a statement if **all** its
words do. Only then does the judge take unions, intersections, complements
and symmetric differences. A program producing both 000 and 111 belongs
to neither set of programs with a fixed first reply.

* For an offer, intersect its program sets over the pasts. In the first
  pair, 15 classes work for each past separately and none works for both.
  The bit `o3` reports `u[t] = 0` at the offer. That is a comparison, and
  one past that leaves a program makes it 0. The next two `o1` values
  check whether the rule changed, including the return of the old rule
  after a demand on step zero alone. In these draws any dependence on a
  discarded sample also leaves no common program.
* In six draws both sides of a meet ask for the same reply, one where a
  sample is a bit p and the other where a past operator does not find p at
  the date of that sample. The operator begins later and never finds it, so
  the offer hangs on the first side alone.
* A comparison does not ask what the run has played
  ([Comparing updates](../../README.md#comparing-updates)). Past operators begin at
  step 0 of the value. Each sample read before it is one unknown bit, the same in both
  values, and `run` can have counted any number of steps (`pasts`).
  For `<=` and `=` the bit `o3` reports
  whether **every** past passes. `!=` holds exactly where `=` does not, so there one
  past that tells the two sets apart is enough. To tell them apart is to find a
  program all of whose words lie in one set and that has a word outside the other
  (`some_program`). In a meet of two complements two words are owed, perhaps behind
  different inputs.

The generator checks the split of 32 true and 52 false comparisons and 42
taken and 42 refused offers. In 8 of the refused ones no value of the unknown samples
leaves a program. Of the refusals, 28
require the warning to name `i2`. No draw needs a ruling on a single sample that was
both unread and discarded.
