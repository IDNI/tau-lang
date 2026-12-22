#!/usr/bin/env python3
"""
Copies of an interpreter: a query changes nothing, a clone goes on by itself,
and an interpreter goes back to a checkpoint. The expected answers are those of
a new interpreter that is given the same steps alone.
"""

import copy

import tau_loader as tau

SPEC = ("always (u[t] = i0[t] && ([t > 0] -> o1[t]:bv[8] = i1[t-1]:bv[8])"
	" && o2[t]:bv[8] = i1[t]:bv[8]).")
RULE = "always o3[t]:bv[8] = i1[t]:bv[8]."


def seen(result):
	step = result.unwrap()
	return ({name: str(v) for name, v in step.outputs.items()}, step.missing,
		(step.update.status, step.update.reason, step.update.revision))


def alone(steps):
	"""What the last of these steps gives on a new interpreter."""
	i = tau.get_interpreter(SPEC).unwrap()
	for inputs in steps:
		last = seen(i.step(inputs))
	return last


def raises(call):
	try:
		call()
	except RuntimeError:
		return True
	return False


def main():
	first = [{"i0": "F.", "i1": 5}, {"i0": RULE, "i1": 6}]
	i = tau.get_interpreter(SPEC).unwrap()
	for inputs in first:
		i.step(inputs).unwrap()

	# a query is a step that is not taken
	before = (i.time_point, i.spec_revision, i.current_spec())
	for inputs in ({"i0": "F.", "i1": 200}, {"i0": "always o4[t]:sbf = 0.",
			"i1": 1}, {"i0": "always (o3[t]:bv[8] = 0 && o3[t]:bv[8] = 1).",
			"i1": 1}):
		assert seen(i.query(inputs)) == alone(first + [inputs])
	assert i.query({"i0": "F."}).unwrap().missing == ["i1"]
	assert not i.query({"i0": "((", "i1": 1})
	assert (i.time_point, i.spec_revision, i.current_spec()) == before

	# clones, by each of their names
	clones = [i.clone(), copy.copy(i), copy.deepcopy(i)]
	for n, j in enumerate(clones):
		inputs = {"i0": "F.", "i1": n}
		assert seen(j.step(inputs)) == alone(first + [inputs])
		assert j.time_point == 3 and i.time_point == 2

	# a checkpoint stays what it was
	at = i.checkpoint()
	assert (at.time_point, at.spec_revision) == (2, 1)
	for value in (7, 8):
		later = [{"i0": "F.", "i1": value}, {"i0": "F.", "i1": 9}]
		i.step(later[0]).unwrap()
		assert seen(i.step(later[1])) == alone(first + later)
		i.restore(at).unwrap()
		assert i.time_point == 2

	# from where a clone is, and not from where another interpreter is
	i.restore(clones[1].checkpoint()).unwrap()
	after = first + [{"i0": "F.", "i1": 1}, {"i0": "F.", "i1": 4}]
	assert seen(i.step(after[-1])) == alone(after)
	other = tau.get_interpreter(SPEC).unwrap()
	r = i.restore(other.checkpoint())
	assert not r and "another run" in r.report.text
	assert i.time_point == 4

	# streams of its own, by name
	out = tau.vector_output_stream()
	options = tau.interpreter_options()
	options.output_remaps["o2"] = out
	j = i.clone(options)
	j.step({"i0": "F.", "i1": 77}).unwrap()
	assert out.get_values() == ["77"], out.get_values()

	# objects dropped while others go on
	for _ in range(20):
		i.checkpoint()
		i.clone()
	assert i.step({"i0": "F.", "i1": 1})

	tau.reset()
	assert raises(i.clone) and raises(i.checkpoint) and not i.restore(at)
	print("ok")


if __name__ == "__main__":
	main()
