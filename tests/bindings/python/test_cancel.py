#!/usr/bin/env python3
"""
A call can be cancelled from another thread, and can have limits of its own.
Python's other threads go on while the engine works, so one of them can
cancel the call or serve the host. A cancelled call ends as one stopped by a
limit does: no value, and a report that says so.
"""

import signal
import threading
import time

import tau_loader as tau

# a text that the engine alone reads for many seconds
LONG = " && ".join(f"x{i} != y{i}" for i in range(1, 321))
SPEC = f"always ({LONG})."
# how long a cancelled call may go on, on a loaded machine
SOON = 5.0


def cancelled(r):
	return not r and any("the call was cancelled" in e
		for e in r.report.errors)


def timed(call):
	start = time.monotonic()
	r = call()
	return r, time.monotonic() - start


def test_another_thread_cancels():
	i = tau.get_interpreter("always o1[t]:tau = i1[t]:tau.").unwrap()
	calls = {
		"sat": lambda l: tau.sat(SPEC, limits=l),
		"valid": lambda l: tau.valid(SPEC, limits=l),
		"realizable": lambda l: tau.realizable(SPEC, limits=l),
		"unsat_core": lambda l: tau.unsat_core(SPEC, limits=l),
		"get_interpreter": lambda l: tau.get_interpreter(SPEC, limits=l),
		"can_extend": lambda l: i.can_extend(SPEC, limits=l),
		"update": lambda l: i.update(SPEC, limits=l),
	}
	for name, call in calls.items():
		token = tau.CancelToken()
		timer = threading.Timer(0.2, token.cancel)
		timer.start()
		r, took = timed(lambda: call(tau.Limits(cancel=token)))
		timer.join()
		assert cancelled(r), f"{name}: {r.report.errors}"
		assert took < SOON, f"{name}: {took}"
		assert token.cancelled
	# nothing of it stays: the interpreter goes on, and so do the decisions
	assert i.step({"i1": True}).unwrap().outputs["o1"].text == "T"
	assert tau.sat("always o1[t]:tau = 0.").value is True


def test_other_threads_go_on():
	ticks = []
	stop = threading.Event()

	def tick():
		while not stop.is_set():
			ticks.append(time.monotonic())
			time.sleep(0.02)

	ticker = threading.Thread(target=tick)
	ticker.start()
	r, took = timed(lambda: tau.sat(SPEC, limits=tau.Limits(time=1)))
	stop.set()
	ticker.join()
	assert not r and any("time limit reached" in e
		for e in r.report.errors), r.report.errors
	# held back by the engine, it ticked once in a call
	assert len(ticks) > 10, len(ticks)


def test_limits_are_the_call_s_own():
	assert tau.get_time_limit() == 0
	r, took = timed(lambda: tau.sat(SPEC, limits=tau.Limits(time=0.3)))
	assert not r and took < SOON, (r.report.errors, took)
	assert tau.get_time_limit() == 0
	# 0 takes off the limit that is set for every call
	tau.set_time_limit(1)
	try:
		assert tau.sat("always o1[t]:tau = 0.",
			limits=tau.Limits(time=0, memory=0)).value is True
	finally:
		tau.set_time_limit(0)
	try:
		tau.sat("always o1[t]:tau = 0.", limits=tau.Limits(time=-1))
	except ValueError:
		pass
	else:
		raise AssertionError("a negative time was taken")


def test_calls_of_two_threads_take_turns():
	wrong = []

	def work(name):
		i = tau.get_interpreter(
			f"always o{name}[t]:sbf = i{name}[t]:sbf.").unwrap()
		for k in range(30):
			value = str(k % 2)
			got = i.step({f"i{name}": value}).unwrap().outputs
			if got[f"o{name}"].text != value:
				wrong.append((name, k, got))

	threads = [threading.Thread(target=work, args=(n,)) for n in (51, 52, 53)]
	for t in threads:
		t.start()
	for t in threads:
		t.join()
	assert not wrong, wrong


def test_ctrl_c_ends_a_call():
	if not hasattr(signal, "setitimer"):
		return

	def interrupt(*_):
		raise KeyboardInterrupt

	before = signal.signal(signal.SIGALRM, interrupt)
	signal.setitimer(signal.ITIMER_REAL, 0.3)
	start = time.monotonic()
	try:
		tau.sat(SPEC)
	except KeyboardInterrupt:
		pass
	else:
		raise AssertionError("the call ended without the exception")
	finally:
		signal.setitimer(signal.ITIMER_REAL, 0)
		signal.signal(signal.SIGALRM, before)
	assert time.monotonic() - start < SOON
	assert tau.sat("always o1[t]:tau = 0.").value is True


def main():
	test_another_thread_cancels()
	test_other_threads_go_on()
	test_limits_are_the_call_s_own()
	test_calls_of_two_threads_take_turns()
	test_ctrl_c_ends_a_call()
	print("limits and cancellation: ok")


if __name__ == "__main__":
	main()
