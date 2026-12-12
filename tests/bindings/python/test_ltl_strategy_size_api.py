#!/usr/bin/env python3
"""
Test script checking the size options of a strategy the binding exposes:
ltl-minimize-strategy keeps a verdict, and set_ltl_strategy_max_states keeps
it at the size of the strategy and below it, with a warning.
"""


import tau_loader as tau
from tau_loader import ltlsynt, verdict

# The binding has no type query, and each option name starts with its family.
HAS_BV = any(n.startswith("bv-") for n in tau.option_names())

ALTERNATION = ("G(o1[t]:bv[1] = 1 -> F(o1[t]:bv[1] = 0)) && "
	"G(o1[t]:bv[1] = 0 -> F(o1[t]:bv[1] = 1)) && "
	"G(o2[t]:bv[1] = 1 -> F(o2[t]:bv[1] = 0)) && "
	"G(o2[t]:bv[1] = 0 -> F(o2[t]:bv[1] = 1)).")

def test_strategy_size():
	# the size of a strategy is ltlsynt's: the GR(1) engine decides the
	# alternation first, with a strategy of its own
	assert tau.set_option("gr1-route", "off")
	assert tau.set_option("ltl-minimize-strategy", "true")
	try:
		assert verdict(tau.realizable(ALTERNATION)) is True
	finally:
		assert tau.set_option("ltl-minimize-strategy", "false")
	tau.set_ltl_minimize_strategy(True)
	try:
		assert tau.get_option("ltl-minimize-strategy").value == "true"
		assert verdict(tau.realizable(ALTERNATION)) is True
	finally:
		tau.set_ltl_minimize_strategy(False)
	assert tau.get_option("ltl-minimize-strategy").value == "false"
	assert tau.get_ltl_strategy_max_states() == 0
	tau.set_ltl_strategy_max_states(2)
	try:
		assert verdict(tau.realizable(ALTERNATION)) is True
		tau.set_ltl_strategy_max_states(1)
		r = tau.realizable(ALTERNATION)
		assert verdict(r) is True, r.report.errors
		assert any("ltl-strategy-max-states" in w
			for w in r.report.warnings), r.report.warnings
	finally:
		tau.set_ltl_strategy_max_states(0)
		assert tau.set_option("gr1-route", "auto")
	assert tau.get_ltl_strategy_max_states() == 0

def main():
	if not ltlsynt():
		tau.skip("no ltlsynt")
	if not HAS_BV:
		tau.skip("the pack has no bv")
	test_strategy_size()
	print("Test passed!")

if __name__ == "__main__":
	main()
