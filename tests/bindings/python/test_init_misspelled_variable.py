#!/usr/bin/env python3
"""
A misspelled TAU_ variable is read by no option: the module's init report
names it beside the variable meant, as the CLI warns at start.
"""

import os
import subprocess
import sys

CHILD = """
import tau_loader as tau
print("\\n".join(tau.init_report().warnings))
"""

def init_warnings(extra):
	env = dict(os.environ, PYTHONPATH=os.pathsep.join(sys.path), **extra)
	return subprocess.run([sys.executable, "-c", CHILD], env=env,
		capture_output=True, text=True, check=True).stdout

def main():
	warned = init_warnings({"TAU_MAX_FIXPOINT_STEP": "5"})
	assert "TAU_MAX_FIXPOINT_STEP" in warned, warned
	assert "TAU_MAX_FIXPOINT_STEPS" in warned, warned
	assert "TAU_MAX_FIXPOINT_STEP" not in init_warnings({}), \
		"warned without the variable"
	print("Test passed!")

if __name__ == "__main__":
	main()
