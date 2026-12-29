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
