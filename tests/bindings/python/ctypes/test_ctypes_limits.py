#!/usr/bin/env python3
"""
The runtime limits and the options of the ctypes binding: every limit the
library names reads back what was set, an unknown name is refused, the
limits that are not a count round-trip too, and every option is set and read
by its command-line name, a bad name or text refused.

Needs TAU_LTL_LIB naming libtau_ctypes and tau_lang.py on PYTHONPATH.
"""

import tau_lang as tau

def test_count_limits_round_trip():
	names = tau.limit_names()
	for expected in ("time_limit", "memory_limit",
			"ltl_mealy_max_states", "compile_max_table_edges",
			"bf_dependence_max_nodes", "ltl_max_observations",
			"ltl_strategy_max_states", "normalize_timeout"):
		assert expected in names, f"{expected} missing from {names}"
	for name in names:
		saved = tau.get_limit(name)
		tau.set_limit(name, 7)
		assert tau.get_limit(name) == 7, name
		tau.set_limit(name, saved)
		assert tau.get_limit(name) == saved, name
	# the per-name spelling of the nanobind module
	tau.set_time_limit(9)
	assert tau.get_time_limit() == 9
	tau.set_time_limit(0)
	assert tau.get_time_limit() == 0

def test_unknown_limit_is_refused():
	for call in (lambda: tau.set_limit("no_such_limit", 1),
			lambda: tau.get_limit("no_such_limit")):
		try:
			call()
		except KeyError:
			continue
		raise AssertionError("an unknown limit name was accepted")

def test_out_of_range_limit_is_refused():
	for name in ("time_limit", "memory_limit"):
		saved = tau.get_limit(name)
		for bad in (-1, 2**64, 2**64 + 100):
			try:
				tau.set_limit(name, bad)
			except ValueError:
				assert tau.get_limit(name) == saved, name
				continue
			raise AssertionError(f"{name} = {bad} was accepted")

def test_other_limits_round_trip():
	tau.set_gc_growth_factor(2.0)
	assert tau.get_gc_growth_factor() == 2.0
	tau.set_gc_growth_factor(1.5)
	for name in ("time_limit", "memory_limit"):
		assert tau.get_limit(name) == 0
		tau.set_limit(name, 30)
		assert tau.get_limit(name) == 30
		tau.set_limit(name, 0)
		assert tau.get_limit(name) == 0
	assert not hasattr(tau, "set_ltl_timeout_sec")
	tau.set_ltl_algorithm("B")
	assert tau.get_ltl_algorithm() == "B"
	tau.set_ltl_algorithm("")
	assert tau.get_ltl_algorithm() == "auto"

def test_options_round_trip():
	names = tau.option_names()
	for expected in ("time-limit", "ltl-propositions", "ba-decision-pins"):
		assert expected in names, f"{expected} missing from {names}"
	# the operations of a tau constant follow its type, no option reads them
	assert "ba-complement" not in names
	assert tau.set_option("time-limit", "9") == "9"
	assert tau.get_limit("time_limit") == 9
	assert tau.set_option("time-limit", "0") == "0"
	assert "ltl-parameters" not in names
	for name, text in (("ltl-propositions", "atoms"),
			("ltl-semantics", "finite")):
		saved = tau.get_option(name)
		assert tau.set_option(name, text) == text, name
		assert tau.set_option(name, saved) == saved, name
	if "bv-bitblast-qf-max-nodes" in names:
		saved = tau.get_option("bv-bitblast-qf-max-nodes")
		assert tau.set_option("bv-bitblast-qf-max-nodes", "0") == "0"
		assert tau.set_option("bv-bitblast-qf-max-nodes", saved) == saved

def test_bad_options_are_refused():
	try:
		tau.get_option("no-such-option")
	except KeyError:
		pass
	else:
		raise AssertionError("an unknown option name was read")
	for name, text in (("no-such-option", "1"),
			("ltl-semantics", "no-such-reading")):
		try:
			tau.set_option(name, text)
		except ValueError as e:
			assert str(e), name
			continue
		raise AssertionError(f"{name} = {text} was accepted")
	assert tau.get_option("ltl-semantics") == "infinite"

def main():
	test_count_limits_round_trip()
	test_unknown_limit_is_refused()
	test_out_of_range_limit_is_refused()
	test_other_limits_round_trip()
	test_options_round_trip()
	test_bad_options_are_refused()
	print("Test passed!")

if __name__ == "__main__":
	main()
