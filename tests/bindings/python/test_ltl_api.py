#!/usr/bin/env python3
"""
Test script checking the LTL verdicts of the binding that
test_ltl_decisions_api.py leaves out: valid over U, W, S and T, and the
configuration error of a spec when no backend is found at all.
"""

import os

import tau_loader as tau
from tau_loader import ltlsynt, verdict

# (spec, valid)
VALID_CASES = [
	("(o1[t] != 0) weak_until (o1[t] = 0).", True),
	("(o1[t] != 0) until (o1[t] = 0).", False),
	("always ((i1[t] = 0) -> ((o1[t] = 0) since (i1[t] = 0))).", True),
	("always (((i1[t] = 0) trigger (o1[t] = 0)) -> (o1[t] = 0)).", True),
]

def test_valid():
	for spec, expected in VALID_CASES:
		got = verdict(tau.valid(spec))
		assert got is expected, f"valid {spec}: {got}"

def test_no_backend():
	# Without ltlsynt the direct fixpoint route decides a full-LTL spec.
	# With the route off its realizability is not decided: the result is a
	# configuration error, never the verdict False, and never UNKNOWN.
	path, spot_bin = os.environ.get("PATH", ""), tau.get_option("spot-bin")
	assert spot_bin, "no spot-bin option"
	os.environ["PATH"] = ""
	assert tau.set_option("spot-bin", ""), "spot-bin refused"
	try:
		assert verdict(tau.realizable("F(o1[t] = 0).")) is True
		assert verdict(tau.realizable("F(i1[t] = 0).")) is False
		assert tau.set_option("ltl-fixpoint-route", "off")
		for command in (tau.realizable, tau.unrealizable):
			r = command("(o1[t] = 0) until (i1[t] = 0).")
			assert not r and r.value is None, \
				f"{command.__name__}: {r.value!r}"
			errors = [str(e) for e in r.report.errors]
			assert any("configuration error" in e for e in errors), \
				f"{command.__name__}: {errors}"
			assert not any("UNKNOWN" in e for e in errors), \
				f"{command.__name__}: {errors}"
	finally:
		assert tau.set_option("ltl-fixpoint-route", "on")
		os.environ["PATH"] = path
		tau.set_option("spot-bin", spot_bin.value)

def main():
	test_no_backend()
	if not ltlsynt():
		tau.skip("valid needs ltlsynt")
	test_valid()
	print("Test passed!")

if __name__ == "__main__":
	main()
