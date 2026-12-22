#!/usr/bin/env python3
"""
A question types no stream for the specifications after it: a decision, and
a build that fails, leave the stream types of the process as they were. A
later specification then takes the same stream with another type, as it does
in a fresh process.
"""

import tau_loader as tau

SATISFIABLE = "always {o}[t]:sbf = {i}[t]:sbf."
CONTRADICTORY = "always {o}[t]:sbf = 0 && {o}[t]:sbf = 1."


def main():
	questions = {
		"sat": tau.sat,
		"unsat": tau.unsat,
		"valid": tau.valid,
		"realizable": tau.realizable,
		"unrealizable": tau.unrealizable,
		"unsat_core": tau.unsat_core,
		"unsat_core, satisfiability":
			lambda spec: tau.unsat_core(spec, realizability=False),
	}
	n = 0
	for name, ask in questions.items():
		for spec in (SATISFIABLE, CONTRADICTORY):
			o, i = f"o{n}k", f"i{n}k"
			n += 1
			answer = ask(spec.format(o=o, i=i))
			assert answer, f"{name}: {answer.report.errors}"
			later = tau.get_interpreter(f"always {o}[t]:tau = {o}[t]:tau.")
			assert later, f"{name} left a type: {later.report.errors}"

	refused = tau.get_interpreter(CONTRADICTORY.format(o="ofail", i="ifail"))
	assert not refused, "a contradictory specification was built"
	later = tau.get_interpreter("always ofail[t]:tau = ofail[t]:tau.")
	assert later, f"a failed build left a type: {later.report.errors}"

	r = tau.get_interpreter("always orun[t]:sbf = 0.")
	assert r, r.report.errors
	asked = r.value.can_extend("always oasked[t]:sbf = 0")
	assert asked and asked.value, asked.report.errors
	later = tau.get_interpreter("always oasked[t]:tau = oasked[t]:tau.")
	assert later, f"can_extend left a type: {later.report.errors}"
	print("decisions leave no types: ok")


if __name__ == "__main__":
	main()
