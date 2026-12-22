#!/usr/bin/env python3
"""
The module writes nothing to the standard streams of its host: what the
engine has to say is in the results. A child does what a host does, with its
standard output and error connected to pipes that nobody reads, which would
stop a process that writes more than a pipe holds; it ends, and both pipes
are empty.
"""

import os
import subprocess
import sys
import tempfile

import tau_loader as tau

CHILD = """
import sys
import tau_loader as tau
tau.set_severity("info")
infos, warnings = 0, 0

def seen(r):
	global infos, warnings
	infos += len(r.report.infos)
	warnings += len(r.report.warnings)
	return r

for k in range(120):
	i = seen(tau.get_interpreter(
		"always o%d[t]:sbf = i%d[t]:sbf." % (100 + k, 100 + k)))
	assert i, i.report.errors
	for value in ("1", "0"):
		assert seen(i.value.step({"i%d" % (100 + k): value}))
	assert seen(i.value.update("always o%d[t]:sbf = 1" % (100 + k)))
	assert seen(i.value.step({"i%d" % (100 + k): "0"}))
r = tau.get_interpreter("always u[t] = i0[t].").unwrap()
refused = seen(r.step({"i0": "always (o5[t] = 0 && o5[t] = 1)."}))
assert refused.value.update.status == "refused"
assert any("rule was not applied" in w for w in refused.report.warnings), \
	refused.report.warnings
for ask in (tau.sat, tau.realizable, tau.valid, tau.unsat_core):
	seen(ask("always (o7[t]:sbf = 0 && o7[t]:sbf = i7[t]:sbf)."))
assert not seen(tau.get_interpreter("always (o7[t]:sbf = 0 && o7[t]:sbf = 1)."))
# an input nobody gave: said, not asked for on the console
awaiting = tau.step(tau.get_interpreter("always o8[t]:sbf = i8[t]:sbf.").unwrap())
assert not awaiting and awaiting.report.awaiting_input, awaiting.report.errors
assert infos, "the lines of the engine are in no report"
with open(sys.argv[-1], "w") as f:
	f.write("done")
"""


def main():
	env = dict(os.environ, PYTHONPATH=os.pathsep.join(sys.path))
	with tempfile.TemporaryDirectory() as folder:
		done = os.path.join(folder, "done")
		out, out_child = os.pipe()
		err, err_child = os.pipe()
		child = subprocess.Popen([sys.executable, "-c", CHILD, done],
			env=env, stdin=subprocess.DEVNULL, stdout=out_child,
			stderr=err_child)
		os.close(out_child)
		os.close(err_child)
		try:
			child.wait(timeout=300)
		except subprocess.TimeoutExpired:
			child.kill()
			child.wait()
			raise AssertionError("the child waits on a full pipe")
		written = {name: os.read(fd, 1 << 16)
			for name, fd in (("stdout", out), ("stderr", err))}
		assert written == {"stdout": b"", "stderr": b""}, written
		assert child.returncode == 0 and os.path.exists(done)

	# a handler takes the messages in place of the reports, by severity
	taken = []
	tau.set_message_handler(lambda severity, text:
		taken.append((severity, text)))
	r = tau.get_interpreter("always o21[t]:sbf = 0.")
	assert r and not r.report.infos, r.report.infos
	assert taken and {s for s, _ in taken} <= {"info", "warning"}, taken
	tau.set_message_handler(None)
	taken.clear()
	assert tau.get_interpreter("always o22[t]:sbf = 0.").report.infos
	assert not taken

	assert tau.get_console() is False
	print("the module is quiet: ok")


if __name__ == "__main__":
	main()
