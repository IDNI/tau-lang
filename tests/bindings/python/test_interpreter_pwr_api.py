#!/usr/bin/env python3
"""
Exercises the interpreter bindings added with the pointwise revision (PWR)
surface: reset, update, current_spec, can_extend, and the module-level
is_realizable oracle, including the error paths, which report through the
returned result.
"""

import tau_loader as tau

HAS_BV = any(n.startswith("bv-") for n in tau.option_names())

def make():
	r = tau.get_interpreter("G(o1[t] = i1[t]).")
	assert r, f"Failed to create interpreter: {r.report.errors}"
	return r.value

def make_typed():
	r = tau.get_interpreter("G(o2[t]:sbf = i2[t]:sbf).")
	assert r, f"Failed to create interpreter: {r.report.errors}"
	return r.value

def run_steps(i, n):
	outputs = []
	for step in range(n):
		assigned = {}
		inputs_r = tau.get_inputs_for_step(i)
		assert inputs_r, f"Failed to get inputs for step: {inputs_r.report.errors}"
		for input_at in inputs_r.value:
			assigned[input_at] = "T." if step % 2 == 0 else "F."
		res = tau.step(i, assigned)
		assert res, f"Failed to step interpreter: {res.report.errors}"
		outputs.append(list(res.value.values()))
	return outputs

def test_reset_replays_from_time_zero():
	i = make()
	first = run_steps(i, 2)
	assert i.time_point == 2, i.time_point
	i.reset()
	assert i.time_point == 0, i.time_point
	# The memo of the step spec must not survive the reset: the replay
	# has to produce the same outputs as the first run, not the
	# default-zero fallback.
	again = run_steps(i, 2)
	assert again == first, (first, again)

def test_update_changes_current_spec_and_reports_on_garbage():
	# A revision handed to update() directly must carry its stream types
	# (the `u` update stream infers them from the running spec, a bare
	# formula cannot), hence the typed spec here. Stream types are
	# process-global, so this uses streams no other test touches.
	i = make_typed()
	before = i.current_spec()
	assert "o2" in before, before
	rev0 = i.spec_revision
	r = i.update("always ([t > 0] -> o2[t]:sbf = i2[t]:sbf | i2[t-1]:sbf)")
	assert r.value is True, r.report.errors
	assert i.spec_revision == rev0 + 1, (rev0, i.spec_revision)
	after = i.current_spec()
	assert after != before, after
	# A rejected revision (the result is unsat) reports False and leaves
	# the running spec alone. The rejection reason travels through as a
	# warning rather than being dropped on the floor.
	r = i.update("always (o2[t]:sbf = i2[t]:sbf && o2[t]:sbf != i2[t]:sbf)")
	assert r.value is False
	assert r.report.warnings, r.report.warnings
	assert i.spec_revision == rev0 + 1, i.spec_revision
	assert i.current_spec() == after
	bad = i.update("this is not a formula ((")
	assert not bad and bad.value is None
	assert bad.report.has_error and bad.report.errors
	# update() types a revision by itself, as a specification is: an
	# untyped stream is tau, the default type, so a stream the run types
	# otherwise is a type error naming the stream and both types, and the
	# running spec is left alone.
	rev1 = i.spec_revision
	bad = i.update("always o2[t] = 1")
	assert not bad and bad.value is None
	assert any("o2:tau in the update, o2:sbf in the run" in e
		for e in bad.report.errors), bad.report.errors
	assert i.spec_revision == rev1, i.spec_revision
	assert i.current_spec() == after

def test_can_extend_reports_on_garbage():
	i = make()
	# untyped, as the running o1: both are tau
	r = i.can_extend("always o1[t] = 1")
	assert r.value is True, r.report.errors
	bad = i.can_extend(")(")
	assert not bad and bad.value is None
	assert bad.report.has_error and bad.report.errors
	bad = make_typed().can_extend("always o2[t] = 1")
	assert not bad and bad.value is None
	assert any("o2:tau in the update, o2:sbf in the run" in e
		for e in bad.report.errors), bad.report.errors

def test_update_names_a_constant_with_another_type():
	# A constant of the run keeps its type: a revision that names it with
	# another type, tau when it gives none, is a type error naming the
	# constant and both types, as for a stream. Types are process-global,
	# so this uses names no other test touches.
	r = tau.get_interpreter("always o3[t]:sbf = <:c3>.")
	assert r, f"Failed to create interpreter: {r.report.errors}"
	i = r.value
	rev = i.spec_revision
	for bad in (i.can_extend("always o4[t] = <:c3>"),
			i.update("always o4[t] = <:c3>")):
		assert not bad and bad.value is None
		assert any("<:c3>:tau in the update, <:c3>:sbf in the run" in e
			for e in bad.report.errors), bad.report.errors
	assert i.spec_revision == rev, i.spec_revision

def test_realizable_after():
	keeps = "always (o5[t]:sbf = o5[t-1]:sbf && o5[t]:sbf = 0)"
	assert tau.realizable_after(keeps, "o5[0]:sbf = 0").value is True
	assert tau.realizable_after(keeps, "o5[0]:sbf = 1").value is False
	bad = tau.realizable_after(keeps, "i5[0]:sbf = 0")
	assert bad.value is None and bad.report.errors
	# the question leaves no stream type behind
	assert tau.realizable("always o5[t]:tau = 0").value is True

def test_is_realizable_verdicts_and_errors():
	assert tau.is_realizable("always o1[t] = i1[t].").value is True
	assert tau.is_realizable("always (o1[t] = 1 && o1[t] = 0).").value is False
	bad = tau.is_realizable("not a spec ((")
	assert not bad and bad.value is None
	assert bad.report.has_error and bad.report.errors

def test_inspection():
	i = make()
	assert i.committed_approval_hash() == ""
	i.commit_realiser("approved")
	assert i.committed_approval_hash() == "approved"
	assert i.current_state()
	missing = i.accumulator_state("no_such_accumulator")
	assert missing and missing.value == ""
	outputs = i.admissible_outputs(4)
	assert outputs and len(outputs.value) > 0
	# no strategy was synthesised for a spec without future operators
	assert i.visualise_mealy_dot() == ""
	traces = i.boundary_traces(1)
	assert traces and traces.value == []
	assert i.determinise() is not None

def test_update_with_a_weak_read_before_step_0():
	# no step was played: i2[t-1] at the update's first step is before step 0,
	# where an update cannot depend on a plain read and a starred one makes the
	# comparison true
	i = make_typed()
	assert i.update("always o2[t]:sbf = i2[t-1]:sbf").value is False
	assert i.can_extend("always o2[t]:sbf = i2[t-1*]:sbf").value is True
	r = i.update("always o2[t]:sbf = i2[t-1*]:sbf")
	assert r.value is True, r.report.errors

def test_inspection_of_a_strategy():
	r = tau.get_interpreter("G (F (o9[t]:bv[1] = 1)).")
	assert r, r.report.errors
	i = r.value
	assert "digraph" in i.visualise_mealy_dot()
	traces = i.boundary_traces(1)
	assert traces and len(traces.value) == 1

def test_set_colors_leaves_reports_plain():
	tau.set_colors(True)
	r = tau.sat("not a spec ((")
	tau.set_colors(False)
	assert not any("\x1b[" in e for e in r.report.errors)

def main():
	test_inspection()
	if HAS_BV:
		test_inspection_of_a_strategy()
	test_set_colors_leaves_reports_plain()
	test_reset_replays_from_time_zero()
	test_update_changes_current_spec_and_reports_on_garbage()
	test_can_extend_reports_on_garbage()
	test_update_with_a_weak_read_before_step_0()
	test_update_names_a_constant_with_another_type()
	test_realizable_after()
	test_is_realizable_verdicts_and_errors()
	if not HAS_BV:
		tau.skip("the strategy inspection needs bv in the pack")
	print("test_interpreter_pwr_api: all checks passed")

if __name__ == "__main__":
	main()
