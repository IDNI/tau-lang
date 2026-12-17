#!/usr/bin/env python3
"""
Every function of the module that runs a command answers a time limit the
command reaches: a result without a value whose report names the limit,
never an exception. The text each call reads is a conjunction the parser
takes 8 s and more to read on a fast core, and under a time limit of 1 s its
reading stops at the limit. The functions whose command reads no text
(get_inputs_for_step, admissible_outputs, step without inputs) finish
before the limit, and only answer without an exception here; the C++ suite
test_api-limit_entries reaches the limit in each of them.

The inspection methods of an interpreter that compute (reset, current_state,
accumulator_state, boundary_traces) run as commands too, and answer a limit
the same way: boundary_traces searches simple paths, exponentially on some
strategies, and under a time limit it ends with an error and no value.

The functions that run no command (the setters and getters of the options,
reset_definitions, tref_count and the other inspection methods of an
interpreter) check no limit.
"""

import tau_loader as tau

LONG = " && ".join(f"x{i} != y{i}" for i in range(1, 321))
SPEC = f"always ({LONG})."

def names_limit(r):
	return any("time limit reached" in e for e in r.report.errors)

def answers_limit(name, call):
	r = call()
	assert not r, f"{name}: a value {r.value!r}"
	assert names_limit(r), f"{name}: {r.report.errors}"

def answers(name, call):
	r = call()
	assert r or r.report.errors, f"{name}: no value and no error"

def test_every_command_answers_the_limit():
	# made before the limit, one for each call that may stop it
	def made(spec):
		r = tau.get_interpreter(spec)
		assert r, r.report.errors
		return r.value
	stepped, extended, updated = (
		made("always o1[t]:tau = i1[t]:tau.") for _ in range(3))
	j = made("always o2[t] = 1.")
	tau.set_time_limit(1)
	try:
		for name, call in (
			("sat", lambda: tau.sat(SPEC)),
			("unsat", lambda: tau.unsat(SPEC)),
			("valid", lambda: tau.valid(SPEC)),
			("realizable", lambda: tau.realizable(SPEC)),
			("unrealizable", lambda: tau.unrealizable(SPEC)),
			("is_realizable", lambda: tau.is_realizable(SPEC)),
			("unsat_core", lambda: tau.unsat_core(SPEC)),
			("apply_preferences",
				lambda: tau.apply_preferences(SPEC, tau.PreferenceOrder())),
			("get_interpreter", lambda: tau.get_interpreter(SPEC)),
			("get_interpreter with options", lambda: tau.get_interpreter(
				SPEC, tau.interpreter_options())),
			("step with inputs", lambda: tau.step(
				stepped, {tau.stream_at("i1", 0): LONG})),
			("interpreter.can_extend",
				lambda: extended.can_extend(SPEC[:-1])),
			("interpreter.update", lambda: updated.update(SPEC[:-1])),
		):
			answers_limit(name, call)
		for name, call in (
			("get_inputs_for_step", lambda: tau.get_inputs_for_step(j)),
			("interpreter.admissible_outputs",
				lambda: j.admissible_outputs(4)),
			("step", lambda: tau.step(j)),
			("interpreter.reset", lambda: j.reset()),
			("interpreter.current_state", lambda: j.current_state()),
			("interpreter.accumulator_state",
				lambda: j.accumulator_state("a")),
			("interpreter.boundary_traces",
				lambda: j.boundary_traces(10**6, 10**6)),
		):
			answers(name, call)
	finally:
		tau.set_time_limit(0)
	# the session goes on
	r = tau.sat("always o3[t] = 1.")
	assert r and r.value is True, r.report.errors

def main():
	test_every_command_answers_the_limit()
	print("Test passed!")

if __name__ == "__main__":
	main()
