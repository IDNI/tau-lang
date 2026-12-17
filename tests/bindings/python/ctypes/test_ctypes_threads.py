#!/usr/bin/env python3
"""
Each thread reads its own results from the ctypes binding: the reason a call
failed and the text a call returned stay those of the calling thread's last
call, whatever another thread calls in between, and threads that call at the
same time each read their own. Every thread sets and reads the same options.

Needs TAU_LTL_LIB naming libtau_ctypes and tau_lang.py on PYTHONPATH.
"""

import ctypes
import subprocess
import sys
import threading

import tau_lang as tau

PARSE_ERROR = "not a spec (("
REALIZABLE = "always o2[t] = i2[t]."

def in_thread(fn):
	"""fn's result, called in a thread of its own."""
	out = []
	t = threading.Thread(target=lambda: out.append(fn()))
	t.start()
	t.join()
	return out[0]

def test_last_error_is_the_calling_threads():
	assert tau.decide(PARSE_ERROR) == tau.Verdict.PARSE_ERROR
	assert in_thread(lambda: tau.decide(REALIZABLE)) == tau.Verdict.REALIZABLE
	assert in_thread(tau.last_error) == ""
	assert tau.last_error().startswith("parse error"), tau.last_error()

def test_a_returned_text_is_the_calling_threads():
	# the pointer itself, read after another thread's call of the same
	# function: ctypes copies a c_char_p result only after the lock is gone
	get_algorithm = ctypes.CFUNCTYPE(ctypes.c_void_p)(
		("tau_lang_get_ltl_algorithm", tau._load()))
	saved = tau.get_ltl_algorithm()
	try:
		tau.set_ltl_algorithm("A")
		mine = get_algorithm()
		def other():
			tau.set_ltl_algorithm("D")
			return tau.get_ltl_algorithm()
		assert in_thread(other) == "D"
		assert ctypes.string_at(mine) == b"A"
	finally:
		tau.set_ltl_algorithm(saved)

def test_every_thread_reads_the_options():
	# the engine's options, not those of the thread that called first
	names = tau.option_names()
	assert "revision-history-steps" in names, names
	assert in_thread(tau.option_names) == names
	saved = tau.get_option("revision-history-steps")
	try:
		in_thread(lambda: tau.set_option("revision-history-steps", "7"))
		assert tau.get_option("revision-history-steps") == "7"
		assert in_thread(lambda: tau.get_option("revision-history-steps")) == "7"
	finally:
		tau.set_option("revision-history-steps", saved)

def test_the_first_thread_may_end():
	r = subprocess.run([sys.executable, "-c",
		"import threading, tau_lang as tau\n"
		"t = threading.Thread(target=tau.option_names)\n"
		"t.start(); t.join()\n"
		"print('revision-history-steps' in tau.option_names())"],
		capture_output=True, text=True)
	assert r.stdout.strip() == "True", r

def test_threads_calling_at_once():
	errors = []

	def loop(formula, verdict, reason):
		for _ in range(40):
			if tau.decide(formula) != verdict:
				errors.append(f"{formula}: {tau.last_error()}")
			if not reason(tau.last_error()):
				errors.append(f"{formula}: last_error {tau.last_error()!r}")

	threads = [
		threading.Thread(target=loop, args=(PARSE_ERROR,
			tau.Verdict.PARSE_ERROR, lambda e: e.startswith("parse error"))),
		threading.Thread(target=loop, args=(REALIZABLE,
			tau.Verdict.REALIZABLE, lambda e: e == "")),
	]
	for t in threads:
		t.start()
	for t in threads:
		t.join()
	assert not errors, errors[:5]

def main():
	test_last_error_is_the_calling_threads()
	test_a_returned_text_is_the_calling_threads()
	test_every_thread_reads_the_options()
	test_the_first_thread_may_end()
	test_threads_calling_at_once()
	print("Test passed!")

if __name__ == "__main__":
	main()
