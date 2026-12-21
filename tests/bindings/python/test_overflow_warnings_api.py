#!/usr/bin/env python3
"""
Test script checking that the binding's realizable and unrealizable warn
about the operations a run reaches, as the REPL and the string API do
(README, "Overflow warnings"): a division by an input that can be 0, also
when the division is inside a definition of the specification.
"""

import tau_loader as tau
from tau_loader import verdict

# The binding has no type query, and each option name starts with its family.
HAS_BV = any(n.startswith("bv-") for n in tau.option_names())

DIVISOR_ZERO = "the divisor is 0"

def warned(r):
	return any(DIVISOR_ZERO in w for w in r.report.warnings)

def test_division_by_an_input():
	if not HAS_BV: return
	spec = "always o1[t]:bv[8] = i1[t]:bv[8] / i2[t]:bv[8]."
	r = tau.realizable(spec)
	assert verdict(r) is True, r.report.errors
	assert warned(r), r.report.warnings
	r = tau.unrealizable(spec)
	assert verdict(r) is False, r.report.errors
	assert warned(r), r.report.warnings

def test_division_inside_a_definition():
	if not HAS_BV: return
	r = tau.realizable("quot(a:bv[8], b:bv[8]) := a / b. "
		"always o1[t]:bv[8] = quot(i1[t]:bv[8], i2[t]:bv[8]).")
	assert verdict(r) is True, r.report.errors
	assert warned(r), r.report.warnings

def test_no_division_no_warning():
	if not HAS_BV: return
	r = tau.realizable("always o1[t]:bv[8] = i1[t]:bv[8].")
	assert verdict(r) is True, r.report.errors
	assert not warned(r), r.report.warnings

if __name__ == "__main__":
	test_division_by_an_input()
	test_division_inside_a_definition()
	test_no_division_no_warning()
	print("ok")
