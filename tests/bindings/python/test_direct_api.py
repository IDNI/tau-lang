#!/usr/bin/env python3
"""
Test script equivalent to test_api-string_api.cpp "using get_inputs_for_step"
"""

import tau_loader as tau

def main():
	# Make the interpreter for a given specification as a string
	r = tau.get_interpreter("G(o[t] = i[t]).")
	assert r, f"Failed to create interpreter: {r.report.errors}"
	i = r.value

	collected_inputs = []
	collected_outputs = []

	step = 0
	while step < 3:
		step += 1

		# Find out what inputs are expected for the next step
		r = tau.get_inputs_for_step(i)
		assert r, f"Failed to get inputs for step: {r.report.errors}"
		inputs = r.value

		# Assign values to the inputs (spec has only `i` input stream)
		assigned_inputs = {}
		for input_at in inputs:
			value = "T." if step % 2 == 0 else "F."
			assigned_inputs[input_at] = value
			collected_inputs.append(value)

		# Step the interpreter with the assigned values
		# and retrieve outputs
		res = tau.step(i, assigned_inputs)
		assert res, f"Failed to step interpreter: {res.report.errors}"
		outputs = res.value

		for _, value in outputs.items():
			collected_outputs.append(value)

	print(f"\nInput values: {collected_inputs}")
	print(f"Outputs values: {collected_outputs}\n")

	inputs_expected = ["F.", "T.", "F."]
	outputs_expected = ["F", "T", "F"]
	assert collected_inputs == inputs_expected, \
		f"Inputs expected {inputs_expected}, got {collected_inputs}"
	assert collected_outputs == outputs_expected, \
		f"Outputs expected {outputs_expected}, got {collected_outputs}"
	print("Test passed!")

if __name__ == "__main__":
	main()
