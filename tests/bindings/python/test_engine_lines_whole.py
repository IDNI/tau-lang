#!/usr/bin/env python3
"""
With the console on (set_console), the engine's lines reach stdout whole and
in order with the host's own. A child builds interpreters, whose info lines the
engine prints, then prints a line of its own and exits. The engine kept its lines in std::cout's buffer and
wrote them in pieces: the child's line landed inside one of them (at the 4096th
byte), and the end of the engine's output was lost.
"""

import os
import subprocess
import sys

import tau_loader as tau

CHILD = """
import sys
import tau_loader as tau
tau.set_console(True)
tau.set_severity("info")
for k in range(60):
	assert tau.get_interpreter("G(o%d[t]:sbf = 0)." % (k + 1))
print("HOST LINE done")
sys.stdout.flush()
"""

def main():
	env = dict(os.environ, PYTHONPATH=os.pathsep.join(sys.path))
	out = subprocess.run([sys.executable, "-c", CHILD], env=env,
		capture_output=True, text=True, check=True).stdout
	lines = out.splitlines()
	assert "HOST LINE done" in lines, repr(out[-400:])
	assert lines.index("HOST LINE done") == max(
		i for i, l in enumerate(lines) if l.strip()), repr(out[-400:])
	starts = sum(1 for l in lines if l.startswith("Temporal normalization"))
	assert starts == 60, f"{starts} whole engine lines of 60"

if __name__ == "__main__":
	main()
