#!/usr/bin/env python3
"""
The realizability verdict of the ctypes binding is the one the nanobind
module gives: a spec whose output must wait on an input the environment
never has to give is unrealizable, a spec with definitions reads with them
applied, and synthesize refuses exactly what decide calls unrealizable or
cannot parse.

Needs TAU_LTL_LIB naming libtau_ctypes and tau_lang.py on PYTHONPATH.
"""

import tau_lang as tau

# The environment may never set i1.
UNTIL_INPUT = "(o1[t] = 1) until (i1[t] = 1)."

def test_verdicts():
	assert tau.decide("always o2[t] = i2[t].") == tau.Verdict.REALIZABLE
	assert tau.decide("always (o3[t] = 1 && o3[t] = 0).") \
		== tau.Verdict.UNREALIZABLE
	assert tau.decide(UNTIL_INPUT) == tau.Verdict.UNREALIZABLE, \
		tau.last_error()

def test_definitions_are_applied():
	assert tau.decide("f(x) := x'. always o4[t] = f(i4[t]).") \
		== tau.Verdict.REALIZABLE, tau.last_error()
	assert tau.decide("f(x) := x'. always o4[t] = f(o4[t]).") \
		== tau.Verdict.UNREALIZABLE, tau.last_error()

def test_parse_error():
	assert tau.decide("not a spec ((") == tau.Verdict.PARSE_ERROR
	assert tau.last_error().startswith("parse error")

def test_synthesize_refuses_unrealizable():
	try:
		tau.synthesize(UNTIL_INPUT)
	except tau.SynthesisError as e:
		assert e.code == tau.SYNTH_UNREALIZABLE, str(e)
	else:
		raise AssertionError("an unrealizable spec was synthesized")
	handle = tau.synthesize("always o5[t] = i5[t].")
	assert handle > 0
	out = tau.mealy_step(handle, {"i5": "T."})
	assert out["outputs"]["o5"] == "T", out
	tau.mealy_free(handle)

def test_synthesize_agrees_with_decide():
	# synthesize decides realizability through the interpreter alone
	for spec in ("always o6[t] = i6[t].", UNTIL_INPUT,
			"always (o3[t] = 1 && o3[t] = 0).",
			"f(x) := x'. always o4[t] = f(o4[t]).",
			"always ([t > 0] -> o7[t] != o7[t-1]).",
			"o8[0] = 1 && always ([t > 0] -> o8[t] = o8[t-1]).",
			"G (o9[t] = i9[t+1]).", "sometimes i1[t] = 1.",
			"always (i2[t] = 0 -> o2[t] = 1) && always (i2[t] = 0 -> o2[t] = 0).",
			"not a spec (("):
		verdict = tau.decide(spec)
		try:
			handle = tau.synthesize(spec)
		except tau.SynthesisError as e:
			expected = {tau.Verdict.UNREALIZABLE: tau.SYNTH_UNREALIZABLE,
				tau.Verdict.PARSE_ERROR: tau.SYNTH_PARSE_ERROR}.get(verdict)
			assert e.code == expected, f"{spec}: {verdict.name}, {e}"
		else:
			assert verdict == tau.Verdict.REALIZABLE, f"{spec}: {verdict.name}"
			tau.mealy_free(handle)
	try:
		tau.synthesize("not a spec ((")
	except tau.SynthesisError as e:
		assert "is not closed" in str(e), str(e)

def main():
	test_verdicts()
	test_definitions_are_applied()
	test_parse_error()
	test_synthesize_refuses_unrealizable()
	test_synthesize_agrees_with_decide()
	print("Test passed!")

if __name__ == "__main__":
	main()
