#!/usr/bin/env python3
"""
The output switches of the CLI, as module functions: the severity silences the
engine's own lines, a word it does not know is refused, highlighting and
charvar reach what the engine prints and parses, and every switch reads back
what its setter sets.
"""

import os
import subprocess
import sys

import tau_loader as tau

CHILD = """
import tau_loader as tau
tau.set_console(True)
tau.set_severity(%r)
assert tau.get_interpreter("G(o1[t]:sbf = 0).")
"""

def lines_of_a_run(level):
	env = dict(os.environ, PYTHONPATH=os.pathsep.join(sys.path))
	return subprocess.run([sys.executable, "-c", CHILD % level], env=env,
		capture_output=True, text=True, check=True).stdout

def test_severity():
	assert "Temporal normalization" in lines_of_a_run("info")
	assert "Temporal normalization" not in lines_of_a_run("warning")
	assert "Temporal normalization" not in lines_of_a_run("error")

def test_a_bad_severity_is_refused():
	r = tau.set_severity("loud")
	assert not r
	assert r.report.has_error and "loud" in r.report.errors[0], r.report.errors
	assert tau.set_severity("warning").value == "warning"
	assert tau.set_severity("error").value == "error"

def test_highlighting():
	spec = "always (o1[t]:sbf = 0 && o2[t]:sbf = 0)."
	tau.set_highlighting(True)
	off = tau.get_interpreter(spec).value.current_spec()
	# the library prints plain text until a host turns colors on
	assert "\x1b[" not in off, off
	tau.set_colors(True)
	coloured = tau.get_interpreter(spec).value.current_spec()
	tau.set_highlighting(False)
	plain = tau.get_interpreter(spec).value.current_spec()
	tau.set_colors(False)
	assert "\x1b[" in coloured, coloured
	assert "\x1b[" not in plain, plain

def test_charvar():
	assert tau.sat("ex x, y (x = 1 && y = 1 && xy = 0).").value is False, \
		"xy reads as x & y"
	tau.set_charvar(False)
	assert tau.sat("ex x, y, xy (x = 1 && y = 1 && xy = 0).").value is True, \
		"xy reads as one name"
	tau.set_charvar(True)

def test_indenting():
	spec = "always (o1[t]:sbf = 0 && o2[t]:sbf = 1)."
	tau.set_indenting(True)
	indented = tau.get_interpreter(spec).value.current_spec()
	tau.set_indenting(False)
	flat = tau.get_interpreter(spec).value.current_spec()
	assert indented != flat, flat

def test_switches_read_back():
	for name in ("charvar", "indenting", "highlighting", "print_types",
			"colors", "preprocessing", "ba_component_factoring",
			"pwr_semantic_fallback", "ltl_compositional",
			"ltl_minimize_strategy", "ltl_verify_strategy",
			"step_definitional_propagation"):
		get, put = getattr(tau, "get_" + name), getattr(tau, "set_" + name)
		saved = get()
		put(not saved)
		assert get() == (not saved), name
		put(saved)
		assert get() == saved, name
	assert tau.set_severity("warning").value == "warning"
	assert tau.get_severity() == "warning"
	assert tau.set_severity("error").value == "error"
	assert tau.get_severity() == "error"

def main():
	test_severity()
	test_a_bad_severity_is_refused()
	test_highlighting()
	test_charvar()
	test_indenting()
	test_switches_read_back()
	print("Test passed!")

if __name__ == "__main__":
	main()
