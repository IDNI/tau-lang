#!/usr/bin/env python3
"""
Test script checking that the options are reached by name from any thread:
the options repository is one for the engine, not the importing thread's own.
"""

import threading
import tau_loader as tau

def main():
	names = tau.option_names()
	assert "time-limit" in names, "the importing thread has no options"
	seen = {}

	def worker():
		seen["names"] = tau.option_names()
		seen["set"] = tau.set_option("time-limit", "5")
		seen["get"] = tau.get_option("time-limit")

	t = threading.Thread(target=worker)
	t.start()
	t.join()
	assert seen["names"] == names, f"worker option names: {seen['names']}"
	assert seen["set"], f"set_option on a worker: {seen['set'].report.errors}"
	assert seen["set"].value == "5", f"read back: {seen['set'].value}"
	assert seen["get"].value == "5", f"get_option on a worker: {seen['get'].value}"
	# the importing thread sees what the worker wrote
	assert tau.get_option("time-limit").value == "5"
	assert tau.set_option("time-limit", "0")

	print("Test passed!")

if __name__ == "__main__":
	main()
