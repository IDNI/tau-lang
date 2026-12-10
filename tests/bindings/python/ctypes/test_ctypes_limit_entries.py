#!/usr/bin/env python3
"""
Every entry of the ctypes binding that runs a command answers a time limit
the command reaches with its error, the last error naming the limit, and
lets no exception out. The text each call reads is a conjunction the parser
takes 8 s and more to read on a fast core, and under a time limit of 1 s its
reading stops at the limit. mealy_input_vars reads no text and finishes
before the limit; the C++ suite test_api-limit_entries reaches the limit in
the api call it makes. The other entries run no command.

Needs TAU_LTL_LIB naming libtau_ctypes and tau_lang.py on PYTHONPATH.
"""

import tau_lang as tau

LONG = " && ".join(f"x{i} != y{i}" for i in range(1, 321))
SPEC = f"always ({LONG})."

def names_limit(text):
	return "time limit reached" in text

def test_every_command_answers_the_limit():
	# made before the limit
	handle = tau.synthesize("always o1[t]:tau = i1[t]:tau.")
	tau.set_limit("time_limit", 1)
	try:
		assert tau.decide(SPEC) == tau.Verdict.INTERNAL_ERR
		assert names_limit(tau.last_error()), tau.last_error()
		try:
			tau.synthesize(SPEC)
		except tau.SynthesisError as e:
			assert e.code == tau.SYNTH_INTERNAL_ERR, str(e)
			assert names_limit(str(e)), str(e)
		else:
			raise AssertionError("synthesize answered under the limit")
		assert tau.mealy_input_vars(handle) == ["i1"]
		try:
			tau.mealy_step(handle, {"i1": LONG})
		except tau.StepError as e:
			assert names_limit(str(e)), str(e)
		else:
			raise AssertionError("mealy_step answered under the limit")
	finally:
		tau.set_limit("time_limit", 0)
		tau.mealy_free(handle)
	# the session goes on
	assert tau.decide("always o2[t] = 1.") == tau.Verdict.REALIZABLE, \
		tau.last_error()

def main():
	test_every_command_answers_the_limit()
	print("Test passed!")

if __name__ == "__main__":
	main()
