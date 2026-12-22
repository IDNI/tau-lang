#!/usr/bin/env python3
"""
The streams of an interpreter and their types are its own: one process holds
interpreters that type the same stream differently, with no reset between them,
and uses them in turn. reset_definitions() leaves them as they are.
"""

import tau_loader as tau


def only_output(i, given):
	outputs = i.step(given).unwrap().outputs
	assert len(outputs) == 1, outputs
	(value,) = outputs.values()
	return value.type, value.text


def main():
	bits = tau.get_interpreter("always o7[t]:sbf = i7[t]:sbf.").unwrap()
	programs = tau.get_interpreter("always o7[t]:tau = i7[t]:tau.").unwrap()
	for _ in range(2):
		assert only_output(bits, {"i7": "1"}) == ("sbf", "1")
		assert only_output(programs, {"i7": "T."}) == ("tau", "T")

	# an accepted update types a stream for its own interpreter alone
	assert bits.update("always o8[t]:sbf = 1").value is True
	assert programs.update("always o8[t]:tau = 0").value is True
	tau.reset_definitions()
	out = bits.step({"i7": "0"}).unwrap().outputs
	assert (out["o8"].type, out["o8"].text) == ("sbf", "1"), out
	out = programs.step({"i7": "F."}).unwrap().outputs
	assert (out["o8"].type, out["o8"].text) == ("tau", "F"), out

	# within one interpreter a stream has one type
	clash = bits.update("always o7[t]:tau = 1")
	assert not clash.value and "o7" in clash.report.text, clash.report.text
	print("Test passed!")


if __name__ == "__main__":
	main()
