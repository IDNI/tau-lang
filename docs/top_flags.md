# Authoring current-step decision flags

A Tau `sbf` value can be neither zero nor one. The clause
`always (o1[t]:sbf = 1:sbf <-> i1[t]:sbf = 1:sbf).` therefore permits
any non-top output when its test fails. If every consumer only asks whether
the output equals one, an author can choose a canonical zero on failure.

Pass the typed result of `api<Node>::get_spec_as_written` to
`author_top_flags<Node>(spec, flag_observation::equal_to_top)` after
including `tau.h` and `top_flags.h`. A successful, non-null handle holds a new formula suitable for
`api<Node>::get_interpreter(handle->get())`. Keep the original available.
A null handle declines authoring. A failed result carries diagnostics.
Normal compilation never invokes this operation.

Only a conjunction of unconditional current-step flag definitions is
eligible. Each output has one driver. A predicate may inspect current inputs
and other defined flags through equality to one. The checker requires an
acyclic dependency order and declines unsupported terms, temporal offsets
and raw reads. Separate predicate definitions and recurrences are outside
this fragment. The caller must also make this observation commitment for
external readers, including downstream applications.

For a driver `(o = 1) <-> P`, the new clauses enforce `P -> o = 1` and
`!P -> o = 0`. For fixed inputs, process the drivers in dependency order.
Each predicate has the same truth value on the source and authored outputs
because each preceding top test agrees. The chosen endpoint satisfies its
original driver. This gives a unique endpoint assignment and preserves every
top test, while reducing the set of allowed raw outputs.

## Input order

For interactive use, keep the original interpreter available. Isolate the
two interpreters' I/O before construction. A step can write to a stream.
Do not run both against the same files or console.

Call `matching_flag_inputs(source, authored)` before reading each frame.
Only use the candidate after a successful true result. Read inputs once,
advance both interpreters with that same frame, and expose only one set of
outputs. Keep the source execution on a mismatch or candidate failure. If
isolating the streams or keeping both interpreters in sync is impractical,
continue with the original alone.
