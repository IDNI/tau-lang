#!/usr/bin/env python3
# The Python binding beyond demo_9.1: the severity of the engine's own lines,
# streams on files and on the console, revisions of a running interpreter
# (can_extend, update), and the budgets with their getters.
#
# Build the module first, from the repository root:
#   TAU_PYTHON=$HOME/.tau/py314/bin/python3 ./dev preset release-binding-python
# then point PYTHONPATH at its folder and run this file:
#   PYTHONPATH=build/release/bindings/python/nanobind python3 demos/demo_9.3-python_streams_revisions_and_budgets.py
#
# The test suite does not run this file.

import os
import sys
import tempfile

import tau

# The engine prints to the same standard output as print. Line buffering keeps
# the two in order when the output goes to a pipe:

sys.stdout.reconfigure(line_buffering=True)


def show(outputs):
    """The outputs of a step, keyed by stream and step."""
    return {f"{s.name}[{s.time_point}]": v for s, v in outputs.items()}


# set_severity picks the lowest level of the lines the engine prints itself,
# as --severity does: trace, debug, info (the default), warning or error.
# error keeps the info lines of a run from printing, such as the temporal
# normalization of each specification. It answers with the word it takes,
# and refuses any other word:

print("severity:", tau.set_severity("error").value)
print("a bad word is refused:", tau.set_severity("loud").report.errors)

# A stream can be a file. file_input_stream.make opens a file to read one
# value per row and file_output_stream.make one to write one value per row;
# both raise when the file cannot be opened. A console output stream prints
# each value: console_prompt_output_stream("o2") as o2[t] := value, and
# console_output_stream() the value alone. (console_input_stream() reads each
# value from standard input, and console_prompt_input_stream("i1") asks for
# it with i1[t] := first.)

work = tempfile.mkdtemp()
source = os.path.join(work, "bits.in")
sink = os.path.join(work, "copy.out")
with open(source, "w") as f:
    f.write("1\n0\n1\n")

opts = tau.interpreter_options()
opts.input_remaps["i1"] = tau.file_input_stream.make(source)
opts.output_remaps["o1"] = tau.file_output_stream.make(sink)
opts.output_remaps["o2"] = tau.console_prompt_output_stream("o2")
i = tau.get_interpreter(
    "always (o1[t]:bv[1] = i1[t]:bv[1] && o2[t]:bv[1] = i1[t]:bv[1]').",
    opts).value

# step reads the inputs from their streams, writes the outputs to theirs and
# returns them. o1 copies the file, o2 prints its complement. The file has
# three rows, so the fourth step fails, and its report says why:

for _ in range(3):
    print("outputs:", show(tau.step(i).value))
print("fourth step:", tau.step(i).report.errors)
with open(sink) as f:
    print("the file of o1:", f.read().split())

# An interpreter takes revisions of the specification it runs, as the update
# stream u does in the REPL (demo_3.5). can_extend asks whether a revision
# would leave the specification realizable, and changes nothing; update
# applies the revision and answers True, or False when it rejects it and
# leaves the specification as it was. current_spec, spec_revision and
# time_point tell the state of the interpreter. Vector streams (demo_9.1)
# hold the values here:

inputs = tau.vector_input_stream(["1", "0", "1", "1"])
copies = tau.vector_output_stream()
complements = tau.vector_output_stream()
opts = tau.interpreter_options()
opts.input_remaps["i3"] = inputs
opts.output_remaps["o3"] = copies
opts.output_remaps["o4"] = complements
j = tau.get_interpreter("always o3[t]:bv[1] = i3[t]:bv[1].", opts).value
tau.step(j)
tau.step(j)
print(j.current_spec(), "| revision", j.spec_revision, "| step", j.time_point)

# The revision adds the output o4, the complement of the input. can_extend
# accepts it and leaves the specification alone; update applies it, and the
# next steps write o4 too:

REVISION = "always o4[t]:bv[1] = i3[t]:bv[1]'"
print("can_extend:", j.can_extend(REVISION).value)
print(j.current_spec(), "| revision", j.spec_revision)
print("update:", j.update(REVISION).value)
print(j.current_spec(), "| revision", j.spec_revision)
tau.step(j)
tau.step(j)
print("o3:", copies.get_values(), "o4:", complements.get_values())

# A revision that cannot hold is refused by both, with the reason in the
# warnings of the report, and the specification keeps its revision:

CONTRADICTION = "always (o4[t]:bv[1] = 0 && o4[t]:bv[1] = 1)"
print("can_extend:", j.can_extend(CONTRADICTION).value)
refused = j.update(CONTRADICTION)
print("update:", refused.value, refused.report.warnings)
print("revision", j.spec_revision)

# Each budget of the engine has a setter and a getter named after its option,
# and the getter reads the value in force. time-limit and memory-limit are 0 by
# default, which is no limit, and revision-history-steps keeps 32 steps (0 keeps
# every step). max-enum-steps is still read and written, but has no effect: the
# time and the memory limit bound the enumeration it once bounded:

print("max-enum-steps", tau.get_max_enum_steps(), "| time-limit",
      tau.get_time_limit(), "| memory-limit", tau.get_memory_limit(),
      "| revision-history-steps", tau.get_revision_history_steps())
tau.set_max_enum_steps(1000)
tau.set_time_limit(60)
print("max-enum-steps", tau.get_max_enum_steps(), "| time-limit",
      tau.get_time_limit())

# The options by name read the same values:

print("time-limit by name:", tau.get_option("time-limit").value)
tau.set_max_enum_steps(0)
tau.set_time_limit(0)

# The tree nodes the engine holds count under the memory limit, as any other
# memory it takes; a run sweeps the ones no live tree holds once they near
# that limit. tref_count tells how many the engine holds:

print("nodes held:", tau.tref_count() > 1)
print("answer:", tau.sat("always o5[t]:bv[1] = i5[t]:bv[1].").value)
