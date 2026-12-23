#!/usr/bin/env python3
"""Types the examples of README.md into tau and compares the answers.

    check_readme_examples.py --tau build/release/tau          the quick examples
    check_readme_examples.py --tau build/release/tau --slow   all of them
    check_readme_examples.py --tau ... --only 'fex'           those that hold a regex
    check_readme_examples.py --text                           no tau: README and
                                                              table fit together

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
    * slow     typed with --slow only: it takes more than about two seconds
    * needs ltlsynt  left out under --without ltlsynt
    # text     a remark

A fenced block of the README without a language must be typed by an entry, at
least its first line that is no remark, or be named under `- first line of the block | why it is
not typed`. A block that is new or changed therefore fails the test until
somebody has typed it. An entry that names a type of a Boolean algebra which
the tau under test was built without is left out. A section of the table starts with `[name]`; --section
types one of them.
"""
import argparse
import concurrent.futures
import os
import re
import resource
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
		self.typed, self.given, self.checks = [], [], []
		self.slow, self.needs, self.seconds = False, set(), 0.0

	def types(self):
		"""The types it names."""
		return set(TYPE.findall(" ".join([t for _, t in self.typed] + self.given)))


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
		if line[1:2] != " " or kind not in ">+<=~!*":
			sys.exit(f"{path}:{number}: not a line of the table: {line}")
		if entry is None:
			entry = Entry(number, section)
			entries.append(entry)
		if kind in ">+":
			entry.typed.append((kind, text))
		elif kind == "<":
			entry.given.append(text)
		elif kind in "=~!":
			entry.checks.append((kind, text))
		elif text == "slow":
			entry.slow = True
		elif text.startswith("needs "):
			entry.needs.update(text.split()[1:])
		else:
			sys.exit(f"{path}:{number}: unknown mark: {text}")
	for e in entries:
		if not e.typed or not e.checks:
			sys.exit(f"{path}:{e.number}: an entry types something and names an answer")
	return entries, left_out


def blocks_without_language(readme):
	"""(line number, first line) of each fenced block without a language.

	Remarks are passed over, and so is a rule of the grammar, `name => ...`."""
	fence = None
	for number, line in enumerate(readme.splitlines(), 1):
		if not line.lstrip().startswith("```"):
			if fence == "" and line.strip() and not line.lstrip().startswith("#"):
				if not re.match(r"\s*\w+\s+=> ", line):
					yield number, line.strip()
				fence = "seen"
			continue
		fence = line.strip()[3:] if fence is None else None


def check_text(readme, entries, left_out):
	"""What of the table does not stand in the README, and the other way round."""
	whole, wrong, typed = squeeze(readme), [], []
	for e in entries:
		# Commands of one README line stand on lines of their own here.
		typed.append(squeeze(". ".join(text for _, text in e.typed)))
		for kind, text in e.typed:
			if kind != ">":
				continue
			bare = squeeze(COMMAND_WORD.sub("", text)).rstrip(".")
			typed.append(squeeze(text))
			if squeeze(text) not in whole and bare not in whole:
				wrong.append(f"examples.txt:{e.number}: the README does not hold: {text}")
	used = set()
	for number, first in blocks_without_language(readme):
		# A remark or an answer stands after the example, behind two spaces.
		first = re.split(r"\s# |\s{2,}", first.removeprefix("tau> "))[0]
		first = squeeze(first).rstrip(".")
		if any(first in t for t in typed):
			continue
		if first in left_out:
			used.add(first)
			continue
		wrong.append(f"README.md:{number}: no entry types this block, and none says why not")
	for block, number in left_out.items():
		if block not in used:
			wrong.append(f"examples.txt:{number}: the README has no such untyped block")
	return wrong


def processor_seconds():
	"""The processor time of the programs this one has started and waited for."""
	used = resource.getrusage(resource.RUSAGE_CHILDREN)
	return used.ru_utime + used.ru_stime


def answers(output):
	return [l.strip() for l in output.splitlines() if l.strip()]


def check_entry(entry, tau, limit):
	"""Types one entry in a folder of its own; what is wrong, or None."""
	folder, start = tempfile.mkdtemp(prefix="readme_example_"), processor_seconds()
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
		entry.seconds = processor_seconds() - start
	output = re.sub(r"\x1b\[[0-9;]*m", "", p.stdout)
	if p.returncode < 0 or p.returncode > 1:
		return f"tau ended with {p.returncode}\n{output}"
	flat, at = one_line(output), 0
	for kind, text in entry.checks:
		if kind == "=":
			lines = [l for l in answers(output) if re.match(r"%\d+: ", l)]
			last = re.sub(r"^%\d+: ", "", lines[-1]) if lines else ""
			if last != text:
				return f"the last answer is not `{text}`\n{output}"
		elif kind == "~":
			found = flat.find(one_line(text), at)
			if found < 0:
				return f"the output does not hold `{text}`" \
					f"{' after the text before it' if at else ''}\n{output}"
			at = found + len(one_line(text))
		elif one_line(text) in flat:
			return f"the output holds `{text}`\n{output}"
	return None


def main():
	a = argparse.ArgumentParser(description=__doc__.split("\n")[0])
	a.add_argument("--tau", help="the program under test")
	a.add_argument("--readme", type=Path, default=HERE.parent.parent / "README.md")
	a.add_argument("--table", type=Path, default=HERE / "examples.txt")
	a.add_argument("--text", action="store_true", help="compare README and table only")
	a.add_argument("--slow", action="store_true", help="type the slow examples too")
	a.add_argument("--without", action="append", default=[], metavar="X",
		help="leave out the entries that need X, such as ltlsynt")
	a.add_argument("--part", metavar="K/N", help="type every N-th entry from the K-th on")
	a.add_argument("--section", help="type the entries of one section")
	a.add_argument("--only", help="type the entries that hold this regular expression")
	a.add_argument("--jobs", type=int, default=2)
	a.add_argument("--limit", type=float, default=600, help="seconds for one entry")
	a.add_argument("--times", action="store_true",
		help="print the processor seconds of each entry, typed one after the other, "
			"to find those to mark `* slow`")
	o = a.parse_args()
	entries, left_out = read_table(o.table)
	if o.text or not o.tau:
		wrong = check_text(o.readme.read_text(), entries, left_out)
		for line in wrong:
			print(line)
		print(f"{len(entries)} entries, {len(wrong)} do not fit")
		return bool(wrong)
	tau = os.path.abspath(o.tau)
	version = subprocess.run([tau, "--version"], text=True,
		stdout=subprocess.PIPE, stderr=subprocess.STDOUT).stdout
	pack = re.search(r"^algebras: (.*)$", version, re.M)
	pack = set(pack.group(1).split(", ")) if pack else set()
	chosen = [e for e in entries
		if (o.slow or not e.slow) and e.types() <= pack
		and not e.needs & set(o.without)
		and (not o.section or e.section == o.section)
		and (not o.only or any(re.search(o.only, t) for _, t in e.typed))]
	if o.part:
		k, n = map(int, o.part.split("/"))
		chosen = chosen[k - 1::n]
	if not chosen:
		sys.exit("no entry was chosen")
	if o.times:
		o.jobs = 1
	bad = 0
	with concurrent.futures.ThreadPoolExecutor(o.jobs) as pool:
		for e, wrong in zip(chosen, pool.map(
				lambda e: check_entry(e, tau, o.limit), chosen)):
			if wrong:
				bad += 1
				typed = "\n".join("  " + t for _, t in e.typed)
				print(f"WRONG examples.txt:{e.number}\n{typed}\n{wrong}", flush=True)
			if o.times:
				print(f"{e.seconds:8.1f} s  examples.txt:{e.number}", flush=True)
	print(f"typed {len(chosen)} of {len(entries)} entries, {bad} wrong")
	return bool(bad)


if __name__ == "__main__":
	sys.exit(main())
