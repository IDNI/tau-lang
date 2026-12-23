#!/usr/bin/env python3
"""
The Python examples of README.md run as they stand there, one after the other
in one namespace. Where the remark behind a line begins with a value, as in
`int(r.outputs["o1"])   # 1`, that value is what the line gives.
"""

import ast
import os
import re

import tau_loader as tau

README = os.path.join(os.path.dirname(os.path.abspath(__file__)),
	"..", "..", "..", "README.md")
VALUE = re.compile(r"None\b|\d|'|\[|\(")

def blocks():
	with open(README, encoding="utf-8") as f:
		text = f.read()
	for m in re.finditer(r"^```python\n(.*?)^```$", text, re.M | re.S):
		yield text.count("\n", 0, m.start()) + 2, m.group(1)

def remark(line):
	"""What stands behind the last `  # ` of the line."""
	_, mark, text = line.rpartition("  # ")
	return text if mark and VALUE.match(text) else None

def run_block(first, source, names):
	"""Runs one block and returns how many of its values were compared."""
	lines, compared = source.splitlines(), 0
	for node in ast.parse(source).body:
		where = f"README.md:{first + node.lineno - 1}"
		expected = remark(lines[node.end_lineno - 1])
		if not isinstance(node, ast.Expr) or expected is None:
			exec(compile(ast.Module([node], []), where, "exec"), names)
			continue
		value = node.value
		if isinstance(value, ast.Call) and getattr(value.func, "id", "") == "print":
			value = value.args[0]
		got = repr(eval(compile(ast.Expression(value), where, "eval"), names))
		assert expected.startswith(got), f"{where}: {got} is not {expected}"
		compared += 1
	return compared

def main():
	# The first example decides a specification that its text leaves open.
	names = {"tau": tau, "spec": "always o1[t]:sbf = i1[t]:sbf."}
	compared = [run_block(first, source, names) for first, source in blocks()]
	assert len(compared) >= 4 and sum(compared) >= 8, compared

if __name__ == "__main__":
	main()
