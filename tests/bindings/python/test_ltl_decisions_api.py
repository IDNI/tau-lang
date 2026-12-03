#!/usr/bin/env python3
"""
Test script checking the LTL decisions the binding exposes: realizable and
sat of each of U, R, W, S, T and G(F) both ways, a liveness guarantee under
an assumption, the strategy export to a file, and the UNKNOWN of an ltlsynt
the ltl-timeout watchdog kills.
"""

import os
import stat
import tempfile

import tau_loader as tau
from tau_loader import ltlsynt, verdict

# (formula, realizable): one realizable and one unrealizable formula per
# operator; the inputs of sat are universal, so sat agrees
CASES = [
	("(i1[t] = 1) U (o1[t] = 1)", True),
	("(o1[t] = 1) U (i1[t] = 1)", False),
	("(i1[t] = 1) R (o1[t] = 1)", True),
	("(o1[t] = 1) R (i1[t] = 1)", False),
	("(o1[t] = 1) W (i1[t] = 1)", True),
	("(i1[t] = 1) W (G(i1[t] = 0))", False),
	("G((i1[t] = 1) S (o1[t] = 1))", True),
	("G((o1[t] = 1) S (i1[t] = 1))", False),
	("G((i1[t] = 1) T (o1[t] = 1))", True),
	("G((o1[t] = 1) T (i1[t] = 1))", False),
	("G(F(o1[t] = 1))", True),
	("G(F(i1[t] = 1))", False),
	("(G(F(i1[t] = 1))) -> (G(F(o1[t] = 1 && i1[t] = 1)))", True),
]

def test_operators():
	for fm, real in CASES:
		assert verdict(tau.realizable(fm + ".")) is real, fm
		assert verdict(tau.sat(fm + ".")) is real, fm
		assert verdict(tau.unrealizable(fm + ".")) is (not real), fm

def test_strategy_export():
	with tempfile.TemporaryDirectory() as d:
		path = os.path.join(d, "strategy.hoa")
		assert tau.set_option("ltl-export-strategy-file", path)
		try:
			assert verdict(tau.realizable("G(F(o2[t] = 1)).")) is True
		finally:
			assert tau.set_option("ltl-export-strategy-file", "")
		with open(path) as f:
			hoa = f.read()
		assert hoa.startswith("HOA: v1"), hoa[:80]
		assert "--END--" in hoa, hoa[-80:]

# An ltlsynt that answers --version and then never answers: the run is
# killed after ltl-timeout seconds. A specification that reads no input is
# then decided by its satisfiability, so `F(o3[t] = 1)` is T; one that reads
# an input has no other route, and its answer is no value with the
# watchdog's report (UNKNOWN), never T or F.
def test_timeout_is_unknown(real):
	with tempfile.TemporaryDirectory() as d:
		slow = os.path.join(d, "ltlsynt")
		with open(slow, "w") as f:
			f.write("#!/bin/sh\n"
				f'case "$1" in --version) exec "{real}" "$@";; esac\n'
				"sleep 30\n")
		os.chmod(slow, stat.S_IRWXU)
		# spot-bin is searched before PATH
		saved_bin = tau.get_option("spot-bin").value
		saved_timeout = tau.get_option("ltl-timeout").value
		assert tau.set_option("spot-bin", d)
		try:
			assert tau.set_option("ltl-timeout", "1")
			no_input = tau.realizable("F(o3[t] = 1).")
			with_input = tau.realizable("F(o1[t]:bv[1] = i1[t]:bv[1]).")
		finally:
			assert tau.set_option("spot-bin", saved_bin)
			assert tau.set_option("ltl-timeout", saved_timeout)
		assert verdict(no_input) is True
		assert not with_input, \
			f"a verdict after the watchdog: {with_input.value!r}"
		text = str(with_input.report)
		assert "killed by the ltl-timeout watchdog" in text, text
		assert any("UNKNOWN" in e for e in with_input.report.errors), \
			with_input.report.errors

def main():
	real = ltlsynt()
	if not real:
		tau.skip("no ltlsynt")
	test_operators()
	test_strategy_export()
	if os.name == "posix":
		test_timeout_is_unknown(real)
	print("Test passed!")

if __name__ == "__main__":
	main()
