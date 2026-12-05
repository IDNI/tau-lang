#!/usr/bin/env python3
"""
A step with the inputs it needs (none here) returns its outputs. The binding
passed api::step's interactive default, whose pause after a step with no
input dropped the outputs of a step that had already advanced time.
"""

import tau_loader as tau

def main():
	r = tau.get_interpreter("always o312[t]:sbf = 1.")
	assert r, f"Failed to create interpreter: {r.report.errors}"
	i = r.value
	observed = []
	for _ in range(2):
		needed = tau.get_inputs_for_step(i)
		assert needed, f"Failed to get inputs for step: {needed.report.errors}"
		assert list(needed.value) == []
		res = tau.step(i, {})
		values = None if res.value is None else {
			(key.name, key.time_point): str(v) for key, v in res.value.items()
		}
		observed.append((i.time_point, values, res.report.awaiting_input))
	expected = [
		(1, {("o312", 0): "1"}, False),
		(2, {("o312", 1): "1"}, False),
	]
	assert observed == expected, f"expected {expected}, got {observed}"

	# the overload without inputs, which reads the remapped streams, returns
	# the same outputs on a fresh interpreter
	r = tau.get_interpreter("always o312[t]:sbf = 1.")
	assert r, f"Failed to create interpreter: {r.report.errors}"
	i = r.value
	observed = []
	for _ in range(2):
		res = tau.step(i)
		values = None if res.value is None else {
			(key.name, key.time_point): str(v) for key, v in res.value.items()
		}
		observed.append((i.time_point, values, res.report.awaiting_input))
	assert observed == expected, f"no-map step: expected {expected}, got {observed}"

if __name__ == "__main__":
	main()
