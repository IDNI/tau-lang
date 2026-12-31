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

An input nobody read refuses an update only where no output fits every value. With the first new input zero, `G (o2[t+1] = 0 || O (i2[t] = 1))` can always write zero. `G (o2[t] = 1 <-> O (i2[t] = 1))` cannot answer both pasts.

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
including a call of `lit` and a visit through `O`, `H` or `S`. The run clock
restricts those visits to the played prefix. A quotation in the running rule
remembers its own past operator through `recall()` even after the first row
expires. A late fixed read of an expired output varies one bit for the date.
At an output that never existed each written comparison varies independently.
Only its visit at run step zero matters here. All of this is for taking an offer.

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
  discarded or absent sample also leaves no common program.
* In six draws the two sides of a meet exclude each other at each past of
  the run, so the offer is refused. Both ask for the same reply, one where the
  sample is a bit p and the other where it is not. Read apart, the samples
  would leave a program. The sample is a discarded output or an unread
  input, also beside a stream that never existed, and each time also
  beside a past operator that looks back before step 0.
* A comparison does not ask what the run has played
  ([Comparing updates](../../README.md#comparing-updates)). It asks every past, the
  empty one too (`pasts`): `run` counts the steps of that past and the past operators
  read them. Both values see the same past. A sample from before it is one unknown
  bit, the same in both. Two pasts are asked once where both values remember the same
  of them and go on reading the same samples. For `<=` and `=` the bit `o3` reports
  whether **every** past passes. `!=` holds exactly where `=` does not, so there one
  past that tells the two sets apart is enough. To tell them apart is to find a
  program all of whose words lie in one set and that has a word outside the other
  (`some_program`). In a meet of two complements two words are owed, perhaps behind
  different inputs.

The generator checks the split of 36 true and 48 false comparisons and 36
taken and 48 refused offers. In 12 of the refused ones no past of the run leaves a
program, and yet the value is not 0, for another past does. Of the refusals, 28
require the warning to name `i2`. No draw needs a ruling on a single sample that was
both unread and discarded.
