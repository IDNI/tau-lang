#!/usr/bin/env python3
"""Types the examples of README.md into tau and compares the answers.

    check_readme_examples.py --tau build/release/tau   types every example
    check_readme_examples.py --tau ... --only 'fex'    those that hold a regex
    check_readme_examples.py --text                    no tau: README and table
                                                       fit together

The table is examples.txt beside this file. Its entries are separated by blank
lines; the first character of a line says what the line is:

    > line     typed, and stands in the README (white space and quotes aside; a
               leading command word such as `sat` need not stand there)
    + line     typed, and does not stand in the README: a setting, a definition
               the text gives in words, or a question that shows what it claims
    < line     given to a console input, or to the prompt of a run
    = text     the last answer is this text, such as T
    ~ text     the output holds this text, after the text of the `~` before it
    ! text     the output does not hold this text
    @ line     the README gives the answers of this entry in this line, in words
               of its own, such as `modular -> 0, 128, 48`
    * needs ltlsynt  left out under --without ltlsynt
    # text     a remark

What --text compares:

- every line of a fenced block, unless it is bash, sh, powershell or python: a
  command is typed by an entry, an answer stands in the entry of the command
  above it, whole or in part and in any order (or is an `@` line of any entry),
  and the values given to a run are those of the entry, in their order. A block
  that holds a rule of the grammar (`name => ...`), remarks and the lines a run
  prints about itself are passed over. A block may be named under
  `- first line of the block | why it is not typed`, and is then not compared;
- a row of a table with an example and a cell that starts with `T` or `F` or is
  REALIZABLE or UNREALIZABLE, and a line of a block with `T` or `F` behind the
  example;
- a sentence that says "`example` is `T`", or answers, gives or stays, or has
  the (`T`) in parentheses. Where two entries type the example, one of them has
  to agree.

It compares no other claim of a sentence (that an example prints a value, say),
and does not see that an answer was taken out of a block.

An entry that names a type of a Boolean algebra which the tau under test was
built without is left out, and the types left out are named. A section of the
table starts with `[name]`; --section types one of them.
"""
import argparse
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
COMMAND_WORD = re.compile(
	r"^(sat|unsat|valid|realizable|unrealizable|normalize|n|solve|qelim|"
	r"whatis|explicit|lgrs|dnf|cnf|nnf|mnf|pnf|explain|unrealizable_core|"
	r"subformulas|run \d+ steps?|run)\s+")


# The types that `tau --version` lists as algebras, besides tau itself.
TYPE = re.compile(r"\b(sbf|qint|qlt|nlang|hsb|bv|int|float|f16|f32|f64|f128)\b")


def squeeze(text):
	"""The text without white space, back quotes and the table's `\\|`."""
	return re.sub(r"[\s`]+", "", text.replace("\\|", "|"))


def one_line(text):
	return re.sub(r"\s+", " ", text).strip()


class Entry:
	def __init__(self, number, section):
		self.number, self.section = number, section
		self.typed, self.given, self.checks, self.said = [], [], [], []
		self.needs = set()

	def types(self):
		"""The types it names."""
		return set(TYPE.findall(" ".join([t for _, t in self.typed] + self.given)))

	def types_text(self, text):
		"""Whether it types this squeezed text: a command, or a part of a line."""
		return text in self.commands or len(text) > 3 and text in self.whole

	def shows(self, line):
		"""Whether a line of the README is an answer or a value of it."""
		line = re.sub(r"^%\d+: ", "", line)
		text = squeeze(line)
		return (text in self.answers or len(text) > 3 and text in self.answer_text
			or text in self.inputs)


def read_table(path):
	"""The entries of the table and the blocks it leaves out."""
	entries, left_out, section, entry = [], {}, "", None
	for number, line in enumerate(path.read_text().splitlines(), 1):
		if not line.strip():
			entry = None
			continue
		if line.startswith("[") and line.endswith("]"):
			section, entry = line[1:-1], None
			continue
		kind, text = line[0], line[2:]
		if kind == "#":
			continue
		if kind == "-":
			block, bar, why = text.rpartition(" | ")
			if not bar or not why.strip():
				sys.exit(f"{path}:{number}: no reason after ` | `")
			left_out[squeeze(block).rstrip(".")] = number
			continue
		if line[1:2] != " " or kind not in ">+<=~!@*":
			sys.exit(f"{path}:{number}: not a line of the table: {line}")
		if entry is None:
			entry = Entry(number, section)
			entries.append(entry)
		if kind in ">+":
			entry.typed.append((kind, text))
		elif kind == "<":
			entry.given.append(text)
		elif kind == "@":
			entry.said.append(text)
		elif kind in "=~!":
			entry.checks.append((kind, text))
		elif text.startswith("needs "):
			entry.needs.update(text.split()[1:])
		else:
			sys.exit(f"{path}:{number}: unknown mark: {text}")
	for e in entries:
		if not e.typed or not e.checks:
			sys.exit(f"{path}:{e.number}: an entry types something and names an answer")
		# Compare the same entry against many lines. Normalize each field once.
		e.commands = {squeeze(c).rstrip(".") for _, t in e.typed for c in (t, COMMAND_WORD.sub("", t))}
		e.whole = squeeze(". ".join(t for _, t in e.typed))
		e.answers = [squeeze(t) for _, t in e.checks]
		e.answer_text = "".join(e.answers)
		e.inputs = set(map(squeeze, e.given))
		e.verdicts = {t for kind, t in e.checks if kind == "="}
	return entries, left_out


def blocks(readme):
	"""The fenced blocks that may hold Tau: their lines with their numbers.

	Remarks are left out, and so is a block of rules of the grammar."""
	language, lines = None, []
	for number, line in enumerate(readme.splitlines(), 1):
		if not line.lstrip().startswith("```"):
			if language is not None and line.strip() \
				and not line.lstrip().startswith("#"):
					lines.append((number, line.strip().removeprefix("tau> ")))
			continue
		if language is None:
			language, lines = line.strip()[3:], []
			continue
		if language not in ("bash", "sh", "powershell", "python") and lines \
			and not any(re.match(r"\w+\s+=> ", l) for _, l in lines):
				yield lines
		language = None


# The question of a run for the value of a console input, and the value given.
PROMPT = re.compile(r"\w+\[\d+\] : \S+ := (.*)$")

# What a run prints about itself, and the end of a solution.
CHATTER = re.compile(r"Temporal normalization of |Execution step: \d+$|"
	r"continue\? \[|\.\.\.$|\}$")


def code_of(line):
	"""The line without the remark or the answer that stands after an example."""
	return squeeze(re.split(r"\s+#\s|\s{2,}", line)[0]).rstrip(".")


# An example with its verdict behind it, and perhaps a remark in parentheses.
WITH_VERDICT = re.compile(r"(.*[^\s>])\s{2,}([TF])(?:\s+\(.*)?$")


def check_block(lines, entries):
	"""The lines of one block that no entry types or shows."""
	of_block, above, rest, asked = [], [], [], 0
	for number, line in lines:
		if above and (m := PROMPT.match(line)):
			if not any(e.given[asked:asked + 1] == [m[1]] for e in above):
				yield f"README.md:{number}: no entry gives this value here: {line}"
			asked += 1
			continue
		if m := WITH_VERDICT.match(line):
			yield from check_verdict(number, [m[1]], m[2], entries)
		code, full = code_of(line), squeeze(line).rstrip(".")
		by = [e for e in entries if e.types_text(code) or e.types_text(full)]
		of_block += by
		if any(e.shows(line) for e in above):
			continue
		if by:
			above, asked = by, 0
		elif not CHATTER.match(line):
			rest.append((number, line, above))
	for number, line, above in rest:
		# The answer of the command above it; without one, of any of the block.
		if not any(e.shows(line) for e in above or of_block) \
			and not any(squeeze(line) in map(squeeze, e.said) for e in entries):
			yield f"README.md:{number}: no entry of the command above types or shows: {line}"


def check_verdict(number, examples, verdict, entries):
	"""A table row or a sentence that gives T or F for an example."""
	texts = [squeeze(COMMAND_WORD.sub("", x)).rstrip(".") for x in examples]
	by = [e for t in texts for e in entries if e.types_text(t)]
	if not by:
		yield f"README.md:{number}: no entry types the example that is {verdict}"
	elif not any(verdict in e.verdicts for e in by):
		yield f"README.md:{number}: the entry of the example does not say {verdict}"


SAYS = re.compile(r"`([^`]+ [^`]+)`\s+(?:(?:is|answers|gives|stays)\s+"
	r"(?:`([TF])`|([TF])\b)|\(`([TF])`\))")

# A cell that gives the verdict of the example of its row, perhaps with a remark.
VERDICT_CELL = re.compile(r"(`?)([TF]|(?:UN)?REALIZABLE)\1(?=$|[,;:. ])")
IN_WORDS = {"REALIZABLE": "T", "UNREALIZABLE": "F"}


def check_text(readme, entries, left_out):
	"""What of the table does not stand in the README, and the other way round."""
	whole, wrong, used = squeeze(readme), [], set()
	for e in entries:
		for kind, text in e.typed:
			bare = squeeze(COMMAND_WORD.sub("", text)).rstrip(".")
			if kind == ">" and squeeze(text) not in whole and bare not in whole:
				wrong.append(f"examples.txt:{e.number}: the README does not hold: {text}")
		for text in e.said:
			if squeeze(text) not in whole:
				wrong.append(f"examples.txt:{e.number}: the README does not say: {text}")
	for lines in blocks(readme):
		first = code_of(lines[0][1])
		if first in left_out:
			used.add(first)
		else:
			wrong += check_block(lines, entries)
	for block, number in left_out.items():
		if block not in used:
			wrong.append(f"examples.txt:{number}: the README has no such untyped block")
	for number, line in enumerate(readme.splitlines(), 1):
		cells = [c.strip() for c in re.split(r"(?<!\\)\|", line)[1:-1]] \
			if line.startswith("|") else []
		for verdict in (IN_WORDS.get(m[2], m[2]) for c in cells
				if (m := VERDICT_CELL.match(c))):
			examples = [c.strip("`") for c in cells if c.startswith("`") and " " in c]
			wrong += check_verdict(number, examples, verdict, entries)
	# The blocks out, the lines kept: a sentence may go over several.
	prose = re.sub(r"^ *```.*?^ *```", lambda m: "\n" * m[0].count("\n"), readme,
		flags=re.S | re.M)
	for m in SAYS.finditer(prose):
		number = prose[:m.start()].count("\n") + 1
		wrong += check_verdict(number, [m[1]], m[2] or m[3] or m[4], entries)
	return wrong


def check_entry(entry, tau, limit):
	"""Types one entry in a folder of its own; what is wrong, or None."""
	folder = tempfile.mkdtemp(prefix="readme_example_")
	try:
		# With console input the lines go to the REPL as a user types them:
		# -e reads no value of a stream.
		commands = [text for _, text in entry.typed]
		flags = ["--benchmarks", "false", "--color", "false"]
		if entry.given:
			args = [*flags, "--legacy-repl", "--status", "false"]
			text = "\n".join(commands + entry.given + ["quit"]) + "\n"
		else:
			# In -e a period ends a command, and a new line does not.
			line = ". ".join(c.rstrip(" .") for c in commands)
			args, text = [*flags, "-e", line], None
		try:
			p = subprocess.run([tau, *args], cwd=folder, text=True, input=text,
				stdin=None if text else subprocess.DEVNULL, errors="replace",
				stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=limit)
		except subprocess.TimeoutExpired:
			return f"no answer after {limit} s"
	finally:
		shutil.rmtree(folder, ignore_errors=True)
	output = re.sub(r"\x1b\[[0-9;]*m", "", p.stdout)
	if p.returncode < 0 or p.returncode > 1:
		return f"tau ended with {p.returncode}\n{output}"
	flat, at = one_line(output), 0
	for kind, text in entry.checks:
		if kind == "=":
			lines = [l for l in map(str.strip, output.splitlines()) if re.match(r"%\d+: ", l)]
			last = re.sub(r"^%\d+: ", "", lines[-1]) if lines else ""
			if last != text:
				return f"the last answer is not `{text}`\n{output}"
		elif kind == "~":
			# `:= 1` is not the beginning of `:= 128`.
			found = re.compile(re.escape(one_line(text))
				+ (r"(?!\w)" if text[-1].isalnum() else "")).search(flat, at)
			if not found:
				return f"the output does not hold `{text}`" \
					f"{' after the text before it' if at else ''}\n{output}"
			at = found.end()
		elif one_line(text) in flat:
			return f"the output holds `{text}`\n{output}"
	return None


def main():
	a = argparse.ArgumentParser(description=__doc__.split("\n")[0])
	a.add_argument("--tau", help="the program under test")
	a.add_argument("--readme", type=Path, default=HERE.parent.parent / "README.md")
	a.add_argument("--table", type=Path, default=HERE / "examples.txt")
	a.add_argument("--text", action="store_true", help="compare README and table only")
	a.add_argument("--without", action="append", default=[], metavar="X",
		help="leave out the entries that need X, such as ltlsynt")
	a.add_argument("--part", metavar="K/N", help="type every N-th entry from the K-th on")
	a.add_argument("--section", help="type the entries of one section")
	a.add_argument("--only", help="type the entries that hold this regular expression")
	a.add_argument("--jobs", type=int, default=2)
	a.add_argument("--limit", type=float, default=600, help="seconds for one entry")
	o = a.parse_args()
	entries, left_out = read_table(o.table)
	if o.text or not o.tau:
		wrong = check_text(o.readme.read_text(), entries, left_out)
		for line in wrong:
			print(line)
		print(f"{len(entries)} entries, {len(wrong)} do not fit")
		return bool(wrong)
	tau = os.path.abspath(o.tau)
	# A setting or a key of the caller would change the answers.
	for name in list(os.environ):
		if name.startswith("TAU_") or name.endswith("_API_KEY"):
			del os.environ[name]
	version = subprocess.run([tau, "--version"], text=True,
		stdout=subprocess.PIPE, stderr=subprocess.STDOUT).stdout
	pack = re.search(r"^algebras: (.*)$", version, re.M)
	if not pack:
		sys.exit(f"{tau} --version names no algebras:\n{version}")
	pack = set(pack.group(1).split(", "))
	if absent := set().union(*(e.types() for e in entries)) - pack:
		print("left out, not in this build:", ", ".join(sorted(absent)))
	chosen = [e for e in entries
		if e.types() <= pack
		and not e.needs & set(o.without)
		and (not o.section or e.section == o.section)
		and (not o.only or any(re.search(o.only, t) for _, t in e.typed))]
	if o.part:
		k, n = map(int, o.part.split("/"))
		chosen = chosen[k - 1::n]
	if not chosen:
		sys.exit("no entry was chosen")
	bad = 0
	with concurrent.futures.ThreadPoolExecutor(o.jobs) as pool:
		for e, wrong in zip(chosen, pool.map(
				lambda e: check_entry(e, tau, o.limit), chosen)):
			if wrong:
				bad += 1
				typed = "\n".join("  " + t for _, t in e.typed)
				print(f"WRONG examples.txt:{e.number}\n{typed}\n{wrong}", flush=True)
	print(f"typed {len(chosen)} of {len(entries)} entries, {bad} wrong")
	return bool(bad)


if __name__ == "__main__":
	sys.exit(main())
