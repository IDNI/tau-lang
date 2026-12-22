#!/usr/bin/env python3
"""
A step that fails is not taken: a limit, a cancellation or a refused input leaves
the interpreter where it was, and the same step can be taken after it.
"""

import tau_loader as tau

SPEC = ("always (u[t] = i0[t] && o1[t]:bv[8] = i1[t]:bv[8]"
	" && ([t > 0] -> o2[t]:bv[8] = i1[t-1]:bv[8])).")
STEPS = [{"i0": "F.", "i1": 5},
	{"i0": "always o3[t]:bv[8] = i1[t]:bv[8] + i1[t-1]:bv[8].", "i1": 6},
	{"i0": "always o1[t]:bv[8] = { 9 }:bv[8].", "i1": 7}, {"i0": "F.", "i1": 8}]


def outputs(result):
	return {name: int(v) for name, v in result.unwrap().outputs.items()
		if v.type == "bv[8]"}


def state(i):
	return (i.time_point, i.spec_revision, i.current_spec())


def main():
	plain = tau.get_interpreter(SPEC).unwrap()
	expected = [outputs(plain.step(inputs)) for inputs in STEPS]

	i = tau.get_interpreter(SPEC).unwrap()
	stops = 0
	for inputs, answer in zip(STEPS, expected):
		before = state(i)
		stop = tau.CancelToken()
		stop.cancel()
		assert not i.step(inputs, limits=tau.Limits(cancel=stop))
		assert not i.step({**inputs, "i1": "(("})
		assert state(i) == before
		# a time that is too short, then longer ones until it is enough
		time = 0.001
		while not (r := i.step(inputs, limits=tau.Limits(time=time))):
			assert state(i) == before
			stops += 1
			time *= 2
		assert outputs(r) == answer, (outputs(r), answer)
	assert state(i) == state(plain)
	print(f"steps that fail are not taken: ok ({stops} ran out of time)")


if __name__ == "__main__":
	main()
