#!/usr/bin/env python3
"""
The result of an update, for a host governed by rules: a rule sent on an
input is applied, is implied already or is refused with its reason, and the
host reads that from the step, never from the outputs. The same rules give the
same results through update() and can_extend().
"""

import tau_loader as tau

ROUTER = ("always ((!(i0[t] = 0)) ? (u[t] = i0[t] && o0[t] = 0)"
	" : o0[t] = 1).")
REFUSED = {
	"always (o5[t]:sbf = 0 && o5[t]:sbf = 1)": "unsat",
	"always i7[t]:sbf = 0": "restricts-inputs",
	"always o5[t]:sbf = i7[t+1]:sbf": "unrealizable",
}


def seen(u):
	return (u.status, u.reason, u.revision)


def main():
	i = tau.get_interpreter(ROUTER).unwrap()

	def give(rule):
		return i.step({"i0": rule}).unwrap()

	r = i.step()
	assert r.value.missing == ["i0"] and not r.value.outputs
	assert i.time_point == 0, "a step without its input was taken"

	assert seen(give("F.").update) == ("none", None, (0, 0))
	rule = "always o5[t]:sbf = 1."
	assert seen(give(rule).update) == ("applied", None, (0, 1))
	assert seen(give(rule).update) == ("unchanged", None, (1, 1))
	spec = i.current_spec()
	for refused, reason in REFUSED.items():
		done = give(refused + ".")
		assert seen(done.update) == ("refused", reason, (1, 1)), \
			(refused, done.update)
		assert done.outputs["o5"].text == "1"
	assert seen(give("o5[t]:sbf = 0.").update) \
		== ("refused", "open-time", (1, 1))
	assert i.current_spec() == spec and i.spec_revision == 1

	at = i.time_point
	wrong = i.step({"i0": "always o5[t]:tau = 1."})
	assert not wrong and "type_error" in " ".join(
		wrong.report.code_names).replace(" ", "_").lower(), \
		wrong.report.code_names
	assert i.time_point == at, "a step with a type error was taken"
	assert i.last_update.reason == "type"

	for ask in (i.can_extend, i.update):
		for refused, reason in REFUSED.items():
			assert ask(refused).value is False
			assert seen(i.last_update) == ("refused", reason, (1, 1))
		assert ask(rule).value is True
		assert seen(i.last_update) == ("unchanged", None, (1, 1))
	told = i.preview("always (i8[t]:sbf = 0 -> o5[t]:sbf = 0).").unwrap()
	assert seen(told.update) == ("applied", None, (1, 2))
	assert [(l.since, l.held) for l in told.lost] == [(2, True)]
	assert "o5[t]" in told.lost[0].statement and "i8[t]" in told.lost[0].where
	assert i.current_spec() == spec and i.spec_revision == 1
	assert i.can_extend("always o5[t]:sbf = 0.").value is True
	assert seen(i.last_update) == ("applied", None, (1, 2))
	assert i.spec_revision == 1, "can_extend changed the run"
	assert i.update("always o5[t]:sbf = 0. always o6[t]:sbf = 1.").value
	assert seen(i.last_update) == ("applied", None, (1, 2))
	print("the result of an update: ok")


if __name__ == "__main__":
	main()
