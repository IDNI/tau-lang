#!/usr/bin/env python3
"""
A step stops at the first input with no value yet, and is stepped again once
it has one: an input that had a value keeps it for that step. i1 took its
first value for step 0 and then gave its second one to the step again.
"""

import tau_loader as tau

def run(i2_late):
	i2 = tau.vector_input_stream()
	o1 = tau.vector_output_stream()
	opts = tau.interpreter_options()
	opts.input_remaps["i1"] = tau.vector_input_stream(["T", "F"])
	opts.input_remaps["i2"] = i2
	opts.output_remaps["o1"] = o1
	r = tau.get_interpreter("G(o1[t] = i1[t] & i2[t]).", opts)
	assert r, f"Failed to create interpreter: {r.report.errors}"
	i = r.value
	if i2_late:
		res = tau.step(i)
		assert not res, "a step without a value for i2 went on"
		assert i.time_point == 0, i.time_point
	i2.put("T")
	i2.put("T")
	for _ in range(2):
		res = tau.step(i)
		assert res, f"Failed to step interpreter: {res.report.errors}"
	return o1.get_values()

def main():
	at_once = run(False)
	assert len(at_once) == 2 and at_once[0] != at_once[1], at_once
	late = run(True)
	assert late == at_once, f"expected {at_once}, got {late}"

if __name__ == "__main__":
	main()
