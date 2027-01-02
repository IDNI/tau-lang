#
# ADT type definitions (repl_evaluator::def_type_cmd) and their effect on
# normalize/sat/unsat/solve/run, once a `type` statement has been accepted
# by the REPL.
#
# `tau -e` is single-valued (only the last -e survives), so every non-`run`
# case below chains its commands with '.' inside ONE -e string -- exactly
# how test_repl-normalize_cmd.cmake/test_repl-sat_cmd.cmake/
# test_repl-solver_cmd.cmake chain a definition and its use. This is not a
# functional requirement for ADT visibility any more: def_type_cmd's own
# `type_defs` storage (repl_evaluator.h/.tmpl.h) is now threaded into
# make_cli()'s get_options as session_type_defs, reaching adt_flatten/
# adt_registry::build (src/adt/adt_flatten.tmpl.h, src/adt/
# adt_types.tmpl.h), so a `type` declared on one REPL line IS visible to a
# later, separately parsed line's `type`-annotated commands -- see the
# `adt-cross_line_*` cases below (via add_multiline_repl_test, tests/repl/
# add_repl_test.cmake), which declare the type on its own line and use it on
# a later one. The one-`-e`-string style above is kept for the rest of this
# file's cases simply because it is the more compact way to write a REPL
# test, not because cross-line would fail.
#
# Member-path/annotation syntax notes (verified against build-Debug/tau
# before being written here):
# - `ex x:Point (x.a = 0)` and `ex x:Point x.a = 0` both annotate the
#   quantified variable, then use a member of it. A '.' with no space on
#   either side, before a letter, is a member path's and ends no command
#   (tau.tgf cli); the REPL once split the second form at that '.' and
#   refused the bare tuple-typed `x`.
# - a variable's ADT type can also be fixed outside any quantifier by
#   comparing an annotated occurrence against the plain one in an equality,
#   e.g. `x:Point = x`, which is what the solve case below uses to keep `x`
#   free (unlike `ex x:Point ...`, which would bind it).
#
include(add_repl_test)

# type_def is accepted and echoed back with its position, mirroring how
# def_input_cmd/def_output_cmd echo "[<n>] ...". Round 1 flagged this as
# untested and the echo turned out to print "[1] Pointa:sbfb:sbf" -- no
# regression here, `to_str()`/tau_tree_printers.tmpl.h simply never had a
# case for type_def/type_parents/type_body/tuple (every other tree printed
# anywhere in the codebase has these erased by adt_flatten before printing;
# def_type_cmd's own echo is the first path that prints one pre-erasure).
# Fixed with on_enter/on_between/on_leave cases for those four node kinds
# ("type ", " of (" + ", "-separated parents + ")", " = ", "{" + ", "-
# separated members + "}"); member_name/typed need no new case, they already
# print "a" then ":sbf" back to back. Renders to "type Point = {a:sbf,
# b:sbf}" (colon, no space -- matching `typed`'s existing print convention
# used everywhere else, e.g. `solve x:sbf = 1`, not a space-separated
# "a: sbf"). Re-parses per parser/tau.tgf: `typed => _ ':' _ type ...` and
# `tuple => ... (_ ',' _ member)* ...` both allow zero surrounding
# whitespace, so this is valid input either way; verified by hand-tracing
# the grammar (no rebuild available yet -- planned manual round-trip check
# is `type Point = {a:sbf, b:sbf}` fed back into `./build-Debug/tau -e` once
# rebuilt).
add_repl_test(adt-type_def
	"type Point = {a: sbf, b: sbf}"
	"\\[1\\] type Point")

# A duplicate member is named as the first clash in written order, whatever
# names the session met before (the first line of each case): B's x clashes
# before its y, and P's a before its y and z. Before, a hash set of string
# ids picked the name, and an earlier unrelated line (`ya`, `abc`) changed
# it.
foreach(_primer "T" "ya" "abc")
	string(MAKE_C_IDENTIFIER "p${_primer}" _id)
	add_multiline_repl_test(adt-duplicate_member_named_in_written_order-${_id}
		"duplicate member in type [(]name=C value=x[)][^~]*duplicate member in type [(]name=R value=a[)]"
		"${_primer}"
		"type A={x:sbf,y:sbf}. type B={w:sbf,x:sbf,y:sbf}. type C of (A,B)={z:sbf}"
		"type P={a:sbf,y:sbf,z:sbf}. type R of (P,P)={e:sbf}"
		FAIL_REGEX "value=[yz][)]")
endforeach()

# normalize over an ADT-typed existential quantifier.
add_repl_test(adt-normalize
	"type Point = {a: sbf, b: sbf}. n ex x:Point (x = 0)"
	": T")

# sat: a Point can be made non-zero.
add_repl_test(adt-sat
	"type Point = {a: sbf, b: sbf}. sat ex x:Point (x != 0)"
	": T")

# unsat: every Point is unequal to 0 is unsatisfiable (x = 0 is reachable).
add_repl_test(adt-unsat
	"type Point = {a: sbf, b: sbf}. unsat all x:Point (x != 0)"
	": T")

# solve with an ADT-typed free variable: the solution is reported per
# flattened component (x.a, x.b), not as a single tuple value.
add_repl_test(adt-solve
	"type Point = {a: sbf, b: sbf}. solve x:Point = x && x.a = 1 && x.b = 0"
	"x\\.a := \\{ 1 \\}:sbf")

# The annotation of a free variable types it in the global scope, wherever
# it is written: inside a quantifier that does not bind it, it still types
# the occurrences outside.
add_repl_test(adt-free_variable_annotated_inside_a_quantifier
	"type Point = {a: sbf, b: sbf}. sat ex x ((x != 0) && (ex y (x:Point = 0)))" ": F")
add_repl_test(adt-free_variable_annotated_outside_a_quantifier
	"type Point = {a: sbf, b: sbf}. sat ex x ((x:Point != 0) && (ex y (x = 0)))" ": F")
# One free variable, two tuple types in two quantifiers: a conflict.
add_repl_test(adt-free_variable_annotated_twice_in_two_quantifiers
	"type Point = {a: sbf, b: sbf}. type Pair = {c: sbf, d: sbf}. sat (ex y (x:Point = 0)) && (ex z (x:Pair = 0))"
	"conflicting type annotations for a variable" NO_FAIL_REGEX)

# unknown member access on a registered ADT type is rejected.
add_repl_test(adt-unknown_member
	"type Point = {a: sbf, b: sbf}. n ex x:Point (x.c = 0)"
	"unknown member in a tuple type" NO_FAIL_REGEX)

# A declared type is a new name: the name of a base type would change what
# every annotation with that name means, so it is refused, for an alias and
# for a tuple. A name that only begins like a base type is a new name.
add_repl_test(adt-type_named_after_a_base_type-alias
	"type sbf = bv[8]. sat x:sbf = {3}:bv[8]"
	"a type cannot be declared with the name of a base type" NO_FAIL_REGEX)
add_repl_test(adt-type_named_after_a_base_type-tau
	"type tau = sbf. sat ex x x:tau = 1"
	"a type cannot be declared with the name of a base type" NO_FAIL_REGEX)
add_repl_test(adt-type_named_after_a_base_type-tuple
	"type bv = {a: sbf}. sat ex x x:bv[8] = {3}:bv[8]"
	"a type cannot be declared with the name of a base type" NO_FAIL_REGEX)
# The message names the type, for each name the README lists.
foreach(_name tau sbf bv int float f16 f32 f64 f128 qint qlt hsb nlang str nat untyped)
	add_repl_test(adt-type_named_after_a_base_type-names_${_name}
		"type ${_name} = bv[8]"
		"a type cannot be declared with the name of a base type [(](name=)?${_name}[)]"
		FAIL_REGEX "type ${_name} = bv" NO_TRACE)
endforeach()
# nat and untyped are core's own type names, no pack lists them, and they are
# refused as well; a type that is only named like them stays a new name.
add_repl_test(adt-type_named_after_nat
	"type nat = bv[8]. sat x:nat = 1"
	"a type cannot be declared with the name of a base type" NO_FAIL_REGEX)
add_repl_test(adt-type_named_after_untyped
	"type untyped = {a: sbf}. sat ex x x:untyped = 0"
	"a type cannot be declared with the name of a base type" NO_FAIL_REGEX)
add_repl_test(adt-type_named_like_nat
	"type nats = bv[8]. valid <:x>:nats = <:x>:bv[8]"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
add_repl_test(adt-type_named_like_a_base_type
	"type bvx = bv[8]. valid <:x>:bvx = <:x>:bv[8]"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")

# --- session-stored types reaching a later, separately parsed line ---------
# Session-stored types now reach later lines: the tuple equality expands
# member-wise even though the type was declared on an earlier line (before
# this fix, the second line's own parse saw no `Point` at all, and `x = y`
# stayed an unflattened, plain-typed equality). Expected output verified
# live against the equivalent SAME-line case ("type Point = ... . n x:Point
# = y:Point" in one -e string): normalize's canonical term ordering prints
# `y.<m> = x.<m>` pairs, not the declaration-order `x.a = y.a && ...` --
# member-wise expansion, not textual order, is what this case asserts. Both
# the conjunct order and each equality's operand order are a tie-break that
# drifts with parser regens (node hash order, per AGENTS.md), so all four
# combinations are accepted.
add_multiline_repl_test(adt-cross_line_tuple_equality
	"((x\\.a:sbf = y\\.a:sbf|y\\.a:sbf = x\\.a:sbf) && (x\\.b:sbf = y\\.b:sbf|y\\.b:sbf = x\\.b:sbf)|(x\\.b:sbf = y\\.b:sbf|y\\.b:sbf = x\\.b:sbf) && (x\\.a:sbf = y\\.a:sbf|y\\.a:sbf = x\\.a:sbf))"
	"type Point = {a: sbf, b: sbf}"
	"n x:Point = y:Point")

# ... and a later same-name re-declaration wins (last-def-wins across
# lines): P2's SECOND declaration (with member `b`) is the one the session
# carries forward, so `x.b` resolves instead of degrading to an unknown/
# base-typed member; `ex x.a, x.b (x.b = 0)` is a tautology (a component can
# always be set to 0), which normalize reduces straight to `T`.
add_multiline_repl_test(adt-cross_line_redeclaration
	": T"
	"type P2 = {a: sbf}"
	"type P2 = {a: sbf, b: sbf}"
	"n ex x:P2 (x.b = 0)")

# --- run over ADT-typed console streams -------------------------------------
# Declaring an ADT-typed input/output stream through the REPL's def_input_cmd/
# def_output_cmd (as opposed to a `definitions`/spec-file-level input_def)
# used to NOT reach adt_flatten_rewrite_io_def (src/adt/adt_flatten.tmpl.h),
# which is what groups a tuple's members behind ONE physical stream/prompt:
# adt_flatten_rewrite's generic dispatch only
# special-cased an input_def/output_def reached through `definitions`/
# `spec_multiline` (the spec-file grammar), never one reached through a
# def_input_cmd/def_output_cmd (the REPL's `cli` grammar) -- so a REPL-
# declared tuple stream's members never got registered into ctx->adt_streams,
# and `run` prompted for `i.a`/`i.b` as two independent plain-sbf streams
# instead of one combined tuple-wire prompt. Fixed by adding a
# `case tau::def_input_cmd: case tau::def_output_cmd:` to
# adt_flatten_rewrite's switch that also calls adt_flatten_rewrite_io_def
# for its ctx-mutating registration side effect, while (unlike the
# definitions/spec_multiline case) keeping the def's own child intact
# afterward -- def_input_cmd()/def_output_cmd() (repl_evaluator.tmpl.h)
# still need it to store/echo.
#
# Round 4 review caught that the fix above was incomplete: that SAME kept-
# intact, still-unflattened io_defs entry is re-spliced into every later
# get_applied() call (normalize/sat/solve/run all go through it), which
# used to fabricate a SECOND, un-grouped "bare root" stream registration in
# ctx alongside the correct per-member one -- rebuild_inputs then also tried
# to read through that stray registration, producing a live
# "(Error) Failed to read from input stream 'i.a'" during THIS test, which
# passed anyway because a raw add_test with only PASS_REGULAR_EXPRESSION
# (no FAIL_REGULAR_EXPRESSION) can't catch it. Fixed in get_applied()
# (repl_evaluator.tmpl.h): an io_defs entry whose root is already present in
# ctx->adt_streams (i.e. a tuple-typed def, already fully registered by its
# own original parse) is now skipped rather than re-spliced -- see that
# function's own comment for why this loses nothing (an ADT-typed def's
# consumer is always in the SAME parse as the def itself, per the
# cross-line-visibility finding above, so there is no later-line use case
# left needing the splice, unlike an ordinary cross-line io def).
#
# FAIL_REGULAR_EXPRESSION "Error" added below per that review, matching the
# rest of this file's add_repl_test-based cases (which get it for free) --
# this is the one raw add_test in this file and the only one that lacked it.
# The old "T./F.q.q" step-loop termination style used by
# test_repl-run_cmd.cmake legitimately produces a "Failed to parse input
# value" error as part of ending an "always" (needs-input-every-step) run,
# which would fail this stricter check -- so the spec below is deliberately
# a single-time-point run (`o[0] = i[0]`, like
# test_repl-run_cmd-continue_or_quit_prompt/quit_finishes_run), which stops
# needing input after step 0 and reaches the continue-or-quit gate; a
# literal "q" there quits cleanly via finish_running(), with no error at
# any point in the transcript.
#
# An empty pending read on an ADT-typed stream must stay silent.
# A plain stream already treats an empty read this way, with no error.
# See tests/unit/test_io_context.cpp for the reader-level cases.
add_multiline_repl_test(adt-run
	"o\\[0\\] := \\{ a: \"1\", b: \"0\" \\}"
	STDIN "type Point = {a: sbf, b: sbf}. i:Point := in console. o:Point := out console. run o[0] = i[0].\\n{ a: \"1\", b: \"0\" }\\nq\\n")

# A malformed ADT tuple literal must re-ask for the same time point.
# test_repl-run_cmd-retry_on_bad_value covers the same contract for a
# scalar value, and tests/unit/test_io_context.cpp covers the reader.
add_multiline_repl_test(adt-run_retry_on_bad_tuple_value
	"o\\[0\\] := \\{ a: \"1\", b: \"0\" \\}"
	NO_FAIL_REGEX STDIN "type Point = {a: sbf, b: sbf}. i:Point := in console. o:Point := out console. run o[0] = i[0].\\nnot a tuple literal\\n{ a: \"1\", b: \"0\" }\\nq\\n")

# An empty quoted member value is refused like a malformed tuple, and the
# same time point is asked again. It used to reach the interpreter as an
# empty value, which a stream's reader takes for the end of the input, so
# the run ended quietly at step 0 and the next line was never read.
add_multiline_repl_test(adt-run_empty_leaf_is_refused
	"o\\[0\\] := \\{ a: \"1\", b: \"0\" \\}"
	NO_FAIL_REGEX STDIN "type Point = {a: sbf, b: sbf}. i:Point := in console. o:Point := out console. run always o[t] = i[t].\\n{ a: \"\", b: \"1\" }\\n{ a: \"1\", b: \"0\" }\\nq\\n")

# ANY get_applied()-driven REPL command after an ADT-typed `run` in the
# same session used to crash: SIGABRT (Debug) / SIGSEGV (Release).
# repl_evaluator's `type_defs`/`rr_defs`/`io_defs` (repl_evaluator.h) stored
# plain `tref` -- a raw, non-owning pointer -- and none of the three were
# walked by `interpreter::maybe_gc()`'s live-ref collection
# (interpreter.tmpl.h), so a stored entry was unprotected from
# `bintree<node>::gc()`, which a `run`'s per-step tree churn can trigger.
# A freed slot got reused by an unrelated node, so the next get_applied()
# call iterated a corrupted entry. Fixed by storing `htref` (an owning
# `std::shared_ptr<htree>`) in all three vectors, the same way `history`/
# `H` (repl_evaluator.h) already protect themselves.
#
# This regression test runs `run` over an ADT stream, then a plain
# `normalize`, then a second `run` over a differently-named ADT stream, all
# in one session. Uses the raw add_test form (interactive -X, like the
# other `run`-driving cases in this file) but WITH
# FAIL_REGULAR_EXPRESSION "Error" -- only the final PASS_REGULAR_EXPRESSION
# (the SECOND run's grouped output) is asserted, since reaching it proves
# every earlier step completed without crashing or being cut short.
# --------------------------------------------------------------------------

# R1: the tuple console prompt is labeled with the ROOT name and a
# wire-shaped hint (continue_running's ADT branch: find_adt_stream_for_member
# + adt_wire_hint, repl_evaluator.tmpl.h/io_context.tmpl.h) -- the only
# automated assertion on that code path. Transcript verified live 2026-08-17:
# the prompt renders as `i[0] := { a: "", b: "" } `.
add_multiline_repl_test(adt-run_prompt_hint
	"i\\[0\\] := \\{ a: \"\", b: \"\" \\}"
	STDIN "type Point = {a: sbf, b: sbf}. i:Point := in console. o:Point := out console. run o[0] = i[0].\\n{ a: \"1\", b: \"0\" }\\nq\\n")

# R2: an alias-typed io def stays ONE plain stream through the REPL: the
# def's typed rewrites to bv[8], run prompts per-value (`i[0] : bv[8] :=`,
# no tuple hint) and the output prints as a single bv value (canonical
# decimal), all verified live 2026-08-17.
add_multiline_repl_test(adt-run_alias_stream
	"o\\[0\\] := \\{ 1 \\}"
	STDIN "type byte = bv[8]. i:byte := in console. o:byte := out console. run o[0] = i[0].\\n#b00000001\\nq\\n")

# R3: type_def echo with parents exercises the printer's type_parents
# on_enter/on_between/on_leave (" of (" + ", "-separated + ")") -- canonical
# "of"/"=" spelling regardless of the "is" the input used.
add_repl_test(adt-type_def_echo_parents
	"type Tagged = {tag: bv[8]}. type Line of (Tagged) is {p: bv[8]}"
	"\\[2\\] type Line of \\(Tagged\\) = \\{p:bv\\[8\\]\\}")
# Only a tuple inherits: a parent list on an alias is refused, whether the
# parent is missing, the alias itself or a tuple.
add_repl_test(adt-alias_with_parents-missing
	"type Broken of (Missing) = sbf"
	"a type with parents must be declared with a tuple body" NO_FAIL_REGEX)
add_repl_test(adt-alias_with_parents-self
	"type D of (D) = sbf"
	"a type with parents must be declared with a tuple body" NO_FAIL_REGEX)
add_repl_test(adt-alias_with_parents-tuple
	"type T = {a: sbf}. type E of (T) = bv[8]"
	"a type with parents must be declared with a tuple body" NO_FAIL_REGEX)

# R4: alias type_def echo exercises the printer's alias type_body (" = "
# followed by type + subtype brackets).
add_repl_test(adt-type_def_echo_alias
	"type byte = bv[8]"
	"\\[1\\] type byte = bv\\[8\\]")
# A declared type takes no parameter, in an annotation, an alias or a
# member: the parameter was dropped, so x:Byte[16] was a bv[8].
add_repl_test(adt-declared_type_with_parameter-annotation
	"type Byte = bv[8]. valid x:Byte[16] = x:bv[8]"
	"a declared type takes no parameter" NO_FAIL_REGEX)
add_repl_test(adt-declared_type_with_parameter-tuple_annotation
	"type P = {a: sbf}. sat x:P[3] = 0"
	"a declared type takes no parameter" NO_FAIL_REGEX)
add_repl_test(adt-declared_type_with_parameter-alias
	"type Byte = bv[8]. type W = Byte[16]"
	"a declared type takes no parameter" NO_FAIL_REGEX)
add_repl_test(adt-declared_type_with_parameter-member
	"type Byte = bv[8]. type Q = {m: Byte[4]}"
	"a declared type takes no parameter" NO_FAIL_REGEX)

# An alias takes one subtype: a second one is a syntax error.
add_repl_test(adt-type_def_alias_two_subtypes
	"type r = bv[8][4]"
	"Syntax Error: Unexpected '\\['" NO_FAIL_REGEX)
# A specification file refuses a tuple member with two sizes: the error stands
# at the second one.
add_raw_repl_test(adt-tuple_member_two_subtypes
	"d=$(mktemp -d) && printf 'type A = {m: bv[8][4]}. x = 0.\\n' > \"$d/s.tau\" && ${TAU_RUN} \"$d/s.tau\" -q < /dev/null; r=$?; rm -rf \"$d\"; echo exit=$r"
	"Unexpected '\\['[^\r\n]*m: bv\\[8\\]\\[.*exit=1" NO_FAIL_REGEX REQUIRES hostfs bv)

# R5: member access on an indexed stream variable in a non-run command --
# must be parenthesized (the documented REPL quirk: without parens the REPL
# splits the command at the period after "]"). Pins the WORKING form; the
# echo renders the flattened member as `always i[t].a:sbf = 0`.
add_repl_test(adt-normalize_io_member
	"type Point = {a: sbf, b: sbf}. i:Point := in console. n always (i[t].a = 0)"
	"always i\\[t\\]\\.a")

# R6: solve reports only the constrained member; an unconstrained tuple
# member is OMITTED from the solution rather than defaulted (by design --
# contrast with the interpreter's partial-copy defaulting, which emits the
# BA's 0). Verified live 2026-08-17: the solution block lists x.a only.
add_repl_test(adt-solve_omits_unconstrained
	"type Point = {a: sbf, b: sbf}. solve x:Point = x && x.a = 1"
	"x\\.a := \\{ 1 \\}:sbf" FAIL_REGEX "x\\.b :=" "Error")

add_multiline_repl_test(adt-run_then_normalize_then_run
	"o2\\[0\\] := \\{ a: \"0\", b: \"1\" \\}"
	STDIN "type Point = {a: sbf, b: sbf}. i:Point := in console. o:Point := out console. run o[0] = i[0].\\n{ a: \"1\", b: \"0\" }\\nq\\ntype Point = {a: sbf, b: sbf}. n ex x:Point (x = 0)\\ntype Point = {a: sbf, b: sbf}. i2:Point := in console. o2:Point := out console. run o2[0] = i2[0].\\n{ a: \"0\", b: \"1\" }\\nq\\nquit\\n")

# A run spec whose `type` declaration was made on an EARLIER line: the
# session-stored type must reach the run command's own parse, or `i[0].a`
# stays an unflattened member access on a tuple-typed io var and the whole
# spec degrades. The crossed (permuted) member copy below is the sharpest
# probe of that degradation: unflattened, it collapses to the STRAIGHT copy
# `o[0]:Point = i[0]:Point` -- losing the permutation -- and the input
# stream then rejects its own wire literal ("Syntax Error: Unexpected end of
# file ... { a: \"1\", b: \"0\" }"), because the tuple was never taken apart
# into per-member streams. Flattened, the members swap: a takes i.b (0) and
# b takes i.a (1). Both members are mentioned so the output is emitted at
# all (see the "member mentioned at NO time point" case in
# tests/integration/test_integration-adt.cpp).
add_multiline_repl_test(adt-cross_line_run_crossed_members
	"o\\[0\\] := \\{ a: \"0\", b: \"1\" \\}"
	STDIN "type Point = {a: sbf, b: sbf}\\ni:Point := in console. o:Point := out console. run (o[0].a = i[0].b) && (o[0].b = i[0].a).\\n{ a: \"1\", b: \"0\" }\\nq\\n")

# Streams defined on separate REPL lines keep their tuple layout in a later
# `run`: the run formula's streams resolve to the type of their definitions.
add_multiline_repl_test(adt-run_streams_defined_on_separate_lines
	"o\\[0\\] := \\{ a: \"1\", b: \"0\" \\}.*o\\[1\\] := \\{ a: \"0\", b: \"1\" \\}"
	FAIL_REGEX "failed to parse"
	STDIN "type Point = {a: sbf, b: sbf}.\\ni : Point := in console.\\no : Point := out console.\\nrun 2 steps always (o[t] = i[t])\\n{ a: \"1\", b: \"0\" }\\n{ a: \"0\", b: \"1\" }\\nq\\n")

# A tuple type no command uses costs nothing to declare and keep: T23 has
# 2^23 flat members, two per member of T22, which every command used to
# list again, for every type of the session.
set(_types "type T0 = {a: sbf}")
foreach(_i RANGE 1 23)
	math(EXPR _j "${_i} - 1")
	list(APPEND _types "type T${_i} = {l: T${_j}, r: T${_j}}")
endforeach()
add_multiline_repl_test(adt-unused_deep_tuple_types
	"%1: T[\r\n]"
	${_types}
	"sat ex x:T1 x = 0"
	"sat ex x:T1 x = 0"
	TIMEOUT 10
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")

# An alias on a constant names the same type as on a variable.
add_repl_test(adt-alias_on_constant_and_variable
	"type byte = bv[8]. n x:byte = {3}:byte"
	": x = \\{ 3 \\}:bv\\[8\\]")
add_repl_test(adt-alias_on_constant_solve
	"type byte = bv[8]. solve x:byte = {3}:byte"
	"x := \\{ 3 \\}:bv\\[8\\]")
add_repl_test(adt-alias_on_constant_meets_its_target
	"type byte = bv[8]. n {3}:byte = {3}:bv[8]"
	": T")

# An alias means its target anywhere: two annotations of one variable with
# two names of one type are no conflict, for a base type and for a tuple
# type, on a free variable, a binder and a stream. Two names of two base
# types still conflict.
add_repl_test(adt-alias_of_alias_annotations_agree
	"type A = bv[8]. type B = A. valid all x (x:A = x:B)"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|conflicting|%2:")
add_repl_test(adt-alias_of_tuple_annotations_agree
	"type K = {a: sbf}. type Q = K. type R = Q. sat <:x>:K = 0 && <:x>:R = 1"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|conflicting|%2:")
add_repl_test(adt-alias_of_tuple_annotations_agree-binder
	"type K = {a: sbf}. type Q = K. sat ex x:K (x = 0 && x:Q = 1)"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|conflicting|%2:")
add_repl_test(adt-alias_of_tuple_annotations_agree-stream
	"type K = {a: sbf}. type Q = K. sat o[0]:K = 0 && o[0]:Q = 1"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|conflicting|%2:")
add_repl_test(adt-aliases_of_two_types_conflict
	"type A = bv[8]. type C = bv[4]. sat x:A = 0 && x:C = 0"
	"conflicting type annotations for a variable" NO_FAIL_REGEX)

# The text of a member is the member: a stored formula over a tuple and a
# formula that names the member without the tuple's type speak of one variable
# x.a, so x = 0 and x.a != 0 do not hold together, and the text the command
# printed is the same formula.
add_multiline_repl_test(adt-member_of_a_stored_formula_is_one_variable
	"%2: F[\r\n]"
	"type K={a:sbf,b:bv[2]}" "x:K = 0" "n %1 && (x.a:sbf != 0)")
add_multiline_repl_test(adt-member_of_a_stored_formula_solved_once
	"%1: x[.]a:sbf = 0 && x[.]b:bv.2. = 0.*no solution"
	"type K={a:sbf,b:bv[2]}" "x:K = 0" "solve %1 && (x.a:sbf != 0)"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|solution: ")
add_multiline_repl_test(adt-stored_formula_is_its_printed_text
	"%2: F[\r\n]"
	"type K={a:sbf,b:bv[2]}" "x:K = 0" "n (%1 && !(x.a:sbf = 0 && x.b:bv[2] = 0))"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}")
# a binder with a member path binds the member of the stored formula's text
add_repl_test(adt-member_binder_binds_the_member
	"n ex x.a:sbf (x.a = 0 && x.b:sbf = 0)"
	"%1: x[.]b:sbf = 0[\r\n]"
	NO_TRACE)
# a member path is no member of the variable before the dot, which is free
add_repl_test(adt-member_and_variable_of_its_root_are_two
	"n x.a:sbf = 0 && x:sbf = 1"
	"%1: (x:sbf = 1 && x[.]a:sbf = 0|x[.]a:sbf = 0 && x:sbf = 1)[\r\n]"
	NO_TRACE)
add_repl_test(adt-member_path_is_substituted
	"subst (x.a:sbf = 0) [x.a / 1]"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|did not match" NO_TRACE)
# The text a tuple definition is listed as defines it again, in a session
# that never saw the tuple's definition: y.a and y.b are two parameters.
add_multiline_repl_test(adt-listed_tuple_definition_reads_back
	"%1: y[.]a:sbf = 0[\r\n]"
	"type K={a:sbf,b:sbf}" "p(y.a:sbf, y.b:sbf) := (y.a:sbf = 0)" "n p(y:K)"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|repeats a parameter")
# A tuple stands where the definition has one: `k(x:P, y:sbf)` has as many
# members as the later k, which would take x.b and y for its tuple.
add_multiline_repl_test(adt-tuple_argument_for_a_scalar_parameter
	"the tuple arguments of a call must stand where its definition has tuple parameters [(]name=k value=x"
	"type P={a:sbf,b:sbf}" "k(x:P, y:sbf) := x.a = y" "k(x:sbf, y:P) := y.a = x" "n k(x:P, y:sbf)"
	FAIL_REGEX "%1:")
add_multiline_repl_test(adt-tuple_argument_for_its_parameter
	"%1: (y[.]a:sbf = x|x:sbf = y[.]a|y[.]a:sbf = x:sbf|x:sbf = y[.]a:sbf)[\r\n]"
	"type P={a:sbf,b:sbf}" "k(x:P, y:sbf) := x.a = y" "k(x:sbf, y:P) := y.a = x" "n k(x:sbf, y:P)")
# the printed form of a call has no tuple in it, one argument per member
add_multiline_repl_test(adt-call_by_members
	"%1: (u:sbf = w|w:sbf = u)(:sbf)?[\r\n]"
	"type P={a:sbf,b:sbf}" "k(x:P, y:sbf) := x.a = y" "n k(u:sbf, v:sbf, w:sbf)")
# The later recurrence takes the calls without an index. Its second
# parameter is the tuple, so k(0, x:P) asks whether x.b is 0.
add_multiline_repl_test(adt-tuple_parameters_of_an_indexed_definition
	"the tuple arguments of a call must stand where its definition has tuple parameters [(]name=k"
	"type P={a:sbf,b:sbf}" "k(x:P, y:sbf) := x.a = y" "k[0](x:sbf, y:P) := y.b = x" "k[n](x:sbf, y:P) := k[n-1](x, y)" "n k(x:P, 0)"
	FAIL_REGEX "%1:")
add_multiline_repl_test(adt-fixed_point_takes_the_tuple_in_the_second_place
	"%1: x[.]b:sbf = 0[\r\n]"
	"type P={a:sbf,b:sbf}" "k(x:P, y:sbf) := x.a = y" "k[0](x:sbf, y:P) := y.b = x" "k[n](x:sbf, y:P) := k[n-1](x, y)" "n k(0, x:P)"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|must stand")
# `g(x:P)` is `g(x.a:sbf, x.b:sbf)`, one head with the `g` before it: the
# replacement is said
add_multiline_repl_test(adt-tuple_definition_replaces_one_of_other_arity
	"this definition replaces one of another number of parameters"
	"type P={a:sbf,b:sbf}" "g(x:sbf, y:sbf) := x = y" "g(x:P) := x.a = 0"
	NO_FAIL_REGEX)
add_multiline_repl_test(adt-definition_replaced_by_its_like_is_not_said
	"[[]1[]] g[(]x[.]a:sbf, x[.]b:sbf[)] := [(]x[.]b:sbf = 0[)]"
	"type P={a:sbf,b:sbf}" "g(x:P) := x.a = 0" "g(y:P) := y.b = 0" "g(x.a:sbf, x.b:sbf) := x.b = 0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|replaces one")

# A 0 or a 1 for a tuple parameter is that constant in every member. `p(0)`
# stayed a call and `p(0:K)` said that no declaration names K.
add_repl_test(adt-zero_and_one_for_a_tuple_parameter
	"type K = {a:sbf, b:bv[2]}. p(x:K) := x = 0. n p(0). n p(0:K). n p(1). n p(1:K). sat p(0)"
	": T[\r\n].*: T[\r\n].*: F[\r\n].*: F[\r\n].*: T[\r\n]")
add_repl_test(adt-zero_for_a_tuple_beside_another_argument
	"type K = {a:sbf, b:bv[2]}. k(x:K, y:sbf) := x.a = y. n k(0, z:sbf). n k(1:K, 1). n k(1, 0)"
	": z:sbf = 0[\r\n].*: T[\r\n].*: F[\r\n]")
# a function has one type for its result and its parameters
add_repl_test(adt-one_for_a_tuple_of_a_function
	"type K = {a:bv[2], b:bv[2]}. f(x:K) := x.b. n f(1) = {3}:bv[2]. n f(0:K) = {3}:bv[2]"
	": T[\r\n].*: F[\r\n]")
# h[2](1) is h[1](0), that is h[0](0): the last call decides.
add_repl_test(adt-zero_for_a_tuple_in_a_recurrence
	"type K = {a:sbf, b:sbf}. h[0](x:K) := x.a = 0. h[n](x:K) := h[n-1](0). n h[2](1). n h[0](1)"
	"%1: T[\r\n].*%2: F[\r\n]")
# The members are those the definition was read with.
add_repl_test(adt-zero_for_a_tuple_declared_again
	"type K = {a:sbf, b:sbf}. p(x:K) := x = 0. type K = {a:sbf}. n p(0). n p(0:K)"
	"%1: T[\r\n].*a tuple argument does not have the members")
add_repl_test(adt-zero_of_a_tuple_for_another_parameter
	"type K = {a:sbf, b:sbf}. k(x:sbf, y:K) := y.a = x. n k(0:K, 0)"
	"the tuple arguments of a call must stand where")
# The last definition of the name with one parameter takes no tuple.
add_repl_test(adt-control-zero_for_a_later_scalar_parameter
	"type K = {a:sbf, b:sbf}. p(x:K) := x = 0. p(x:sbf) := x = 1. n p(0). n p(1)"
	"%1: F[\r\n].*%2: T[\r\n]")
add_repl_test(adt-control-one_argument_per_member
	"type K = {a:sbf, b:sbf}. p(x:K) := x = 0. n p(0, 0). n p(0, 1)"
	"%1: T[\r\n].*%2: F[\r\n]")

# An alias means its base type anywhere a type stands, also below a binder that
# names the base type itself, where any declared type was taken for a tuple, and
# at the member of a variable of no known type, where the alias was said to be
# undeclared.
add_repl_test(adt-alias_below_a_binder_of_its_base_type
	"type A = bv[2]. n ex b:bv[2] (b:A = 0). n all b:bv[2] (b:A = 0). sat ex b:bv[2] (b:A = {1} && b:bv[2] = {1})"
	"%1: T[\r\n].*%2: F[\r\n].*%3: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|conflicting|is not one of" REQUIRES bv)
add_repl_test(adt-alias_below_a_formal_of_its_base_type
	"type A = bv[2]. p(b:bv[2]) := b:A = {1}. n p({1}:bv[2]). n p({2}:bv[2])"
	"%1: T[\r\n].*%2: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|conflicting|is not one of" REQUIRES bv)
add_repl_test(adt-alias_at_a_member_of_an_untyped_variable
	"type A = bv[2]. n x.b:A = {1}:A && x.b:bv[2] = y"
	"%1: [^\r\n]*x[.]b:bv[[]2[]] = [{] 1 [}]:bv[[]2[]]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|conflicting|is not one of" REQUIRES bv)
add_repl_test(adt-control-alias_of_another_type_below_a_binder
	"type A = bv[2]. n ex b:sbf (b:A = 0)"
	"conflicting type|Incompatible type"
	NO_TRACE FAIL_REGEX "%1:" REQUIRES bv)
add_repl_test(adt-control-tuple_below_a_scalar_binder
	"type K = {a:sbf}. n ex b:sbf (b:K = 0)"
	"conflicting type annotations for a variable"
	NO_TRACE FAIL_REGEX "%1:")

# A binder or a definition formal that is not a tuple hides a tuple variable
# of its name: inside its scope, the name means the binder. Each case runs
# once with the binder named x, like the tuple, and once named z. Renaming a
# bound variable keeps the answer, so both must give the answer of the z
# spelling.
foreach(v x z)
	# The outer x.a can be 0, and the inner two-bit variable can be 2.
	add_repl_test(adt-scalar_binder_hides_tuple-sat_ex-${v}
		"type P = {a:sbf}. sat ex x:P (x.a = 0 && (ex ${v}:bv[2] (${v} = {2}:bv[2])))"
		"%1: T[\r\n]"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
	# No one-bit value differs from both 0 and 1.
	add_repl_test(adt-scalar_binder_hides_tuple-sat-${v}
		"type P = {a:bv[2]}. sat ex x (x:P = 0 && (ex ${v}:bv[1] (${v} != 0 && ${v} != 1)))"
		"%1: F[\r\n]"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
	# Every one-bit value is 0 or 1.
	add_repl_test(adt-scalar_binder_hides_tuple-valid-${v}
		"type P = {a:bv[2]}. valid all x:P (x.a = 0 || (all ${v}:bv[1] (${v} = 0 || ${v} = 1)))"
		"%1: T[\r\n]"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
	add_repl_test(adt-scalar_binder_hides_tuple-normalize-${v}
		"type P = {a:bv[2]}. normalize x:P = 0 && (ex ${v}:bv[1] (${v} != 0 && ${v} != 1))"
		"%1: F[\r\n]"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
	# The inner universal holds, so only x.a = 0 is left.
	add_repl_test(adt-scalar_binder_hides_tuple-solve-${v}
		"type P = {a:bv[2]}. solve x:P = 0 && (all ${v}:bv[1] (${v} = 0 || ${v} = 1))"
		"solution: [{][\r\n]+[ \t]+x[.]a := [{] 0 [}]:bv\\[2\\][\r\n]+[}]"
		NO_TRACE FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o solution")
	# o1 = 0 and a tuple with x.a = 0 meet every step.
	add_repl_test(adt-scalar_binder_hides_tuple-realizable-${v}
		"type P = {a:bv[2]}. realizable always (ex x:P (x.a = o1[t]:bv[2] && (all ${v}:bv[1] (${v} = 0 || ${v} = 1))))"
		"%1: T[\r\n]"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
	# Some x has x.a != 0, and the inner universal holds, so o1[0] = 1.
	add_repl_test(adt-scalar_binder_hides_tuple-run-${v}
		"type P = {a:bv[2]}. o1:tau := out console. run 1 step always (all x:P (x.a = 0 || (o1[t] = 1 <-> (all ${v}:bv[1] (${v} = 0 || ${v} = 1)))))"
		"o1\\[0\\] := T"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o1\\[0\\] := F")
	# An sbf other than 0 and 1 exists, so the inner universal fails.
	add_repl_test(adt-scalar_binder_hides_tuple-sbf-${v}
		"type P = {a:bv[1]}. valid ex x:P (x.a = 0 && (all ${v}:sbf (${v} = 0 || ${v} = 1)))"
		"%1: F[\r\n]"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
	# The one-bit identity maps 1 to 1, and the free tuple can be 0.
	add_repl_test(adt-scalar_binder_hides_tuple-formal-${v}
		"type P = {a:bv[2]}. f(${v}:bv[1]) := ${v}. sat ex x (x:P = 0 && f({1}:bv[1]) = 1)"
		"%1: T[\r\n]"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
	# A binder without a type hides the tuple too: the inner variable takes
	# the two-bit type of {2}.
	add_repl_test(adt-scalar_binder_hides_tuple-unannotated-${v}
		"type P = {a:bv[2]}. sat ex x (x:P = 0 && (ex ${v} (${v} = {2}:bv[2])))"
		"%1: T[\r\n]"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
endforeach()

# A tuple-typed stream declared as an input and then as an output is an
# output: the redeclaration takes its members out of the inputs.
add_repl_test(adt-stream_redeclaration-input_to_output-run
	"type Point = {a: sbf, b: sbf}. p3:Point := in console. p3:Point := out console. run 1 step always p3[t] = 0"
	"p3\\[0\\] := \\{ a: \"0\", b: \"0\" \\}"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|unsat")

# A stream and a variable of one name are two names: the tuple type of the
# stream o does not type the scalar o, and some rational is neither 0 nor 1.
add_repl_test(adt-stream_type_does_not_type_variable
	"type K={a:bv[1]}. sat ex o (o:qlt!=0 && o:qlt!=1 && o[0]:K=0)"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")

# A stream keeps the members of the type it was declared with: declaring the
# type again does not change the member streams it reads. The environment
# can input 1 to o.a, so o[0] = 0 is not realizable.
add_multiline_repl_test(adt-stream_keeps_declared_members
	"%1: F[\r\n]"
	"type K={a:sbf}" "o:K:=in console" "type K={b:sbf}" "realizable o[0]=0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
# The same when the type name is declared again as an alias: o[0] and its
# member o[0].a are still the input o.a.
add_multiline_repl_test(adt-stream_keeps_declared_members-alias
	"%1: F[\r\n]"
	"type K={a:sbf}" "o:K:=in console" "type K=bv[8]" "realizable o[0]=0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:|o\\[0\\]:K")
add_multiline_repl_test(adt-stream_keeps_declared_members-alias_member
	"%1: F[\r\n]"
	"type K={a:sbf}" "o:K:=in console" "type K=bv[8]" "realizable (o[0].a=0)"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:|Invalid formula|%1: a")

# A definition keeps the members of the tuple type it was read with: a call
# expands its argument by those members, by name, after the type is declared
# again with its members in another order. f reads the member a, so
# f(x) = x.b does not hold for a = 0, b = 1.
add_multiline_repl_test(adt-definition_keeps_declared_members
	"%1: F[\r\n]"
	"type K={a:sbf,b:sbf}" "f(x:K):sbf := (x.a)" "type K={b:sbf,a:sbf}" "valid all x (f(x:K)=x.b)"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
# ... and an argument without those members is refused.
add_multiline_repl_test(adt-definition_member_missing_refused
	"a tuple argument does not have the members its definition was read with"
	"type K={a:sbf,b:sbf}" "f(x:K):sbf := (x.a)" "type K={a:sbf,c:sbf}" "valid (f(x:K)=x.a)"
	NO_FAIL_REGEX)

# A definition the REPL refuses after reading it leaves the stored one's
# tuple formals alone: g[n] is unbound in f's head, so the second f is
# refused, and f(y:P) is still checked against the members of the stored f
# (a, b), which the redeclared P (c) does not have.
add_multiline_repl_test(adt-refused_definition_keeps_stored_formals
	"a tuple argument does not have the members its definition was read with"
	"type P={a:sbf,b:sbf}" "f(x:P) := x.a = x.b" "type P={c:sbf}" "g[0](y) := y = 0" "g[n](y) := g[n-1](y)" "f(x:P) := g[n](x.c)" "sat f(y:P)"
	NO_FAIL_REGEX)

# A '.' with no space on either side ends no command, and directly before
# a letter it is the '.' of a member path (tau.tgf cli): the body of
# `f(x:P) := x.a = x.b` is the equation, without parentheses, not the term
# x followed by the commands `a = x` and `b`. f(y) holds only where y.a and
# y.b are equal.
add_multiline_repl_test(adt-member_path_after_define_unparenthesized
	"%1: F[\r\n]"
	"type P={a:sbf,b:sbf}" "f(x:P) := x.a = x.b" "sat ex y (f(y:P) && y.a = 0 && y.b = 1)"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:|tuple-typed")
# the same in the body of a quantifier
add_multiline_repl_test(adt-member_path_in_unparenthesized_quantifier
	"%1: T[\r\n]"
	"type P={a:sbf,b:sbf}" "sat ex x:P x.a = 0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:|tuple-typed")
# ... on one line too, where a '.' and a space end each command
add_repl_test(adt-member_path_then_command_on_one_line
	"type P={a:sbf,b:sbf}. f(x:P) := x.a = x.b. sat ex y (f(y:P) && y.a = 0 && y.b = 1)"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:|tuple-typed")
# A '.' with a space after it or before it still ends a definition: two
# definitions on one line, h(z) && k(z) needs z = 0 and z = 1.
add_multiline_repl_test(adt-dot_space_still_ends_definitions
	"%1: F[\r\n]"
	"h(x) := x = 0. k(y) := y = 1." "sat ex z (h(z) && k(z))"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
add_multiline_repl_test(adt-space_dot_still_ends_definitions
	"%1: F[\r\n]"
	"h(x) := x = 0 .k(y) := y = 1" "sat ex z (h(z) && k(z))"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
# A command written right after a '.' with no space on either side is no
# command of its own: the line is refused with a hint, and no part of it
# runs.
add_repl_test(adt-glued_dot_before_command_hint
	"sat x = 0.q"
	"hint: the '.' at 1:10 ends no command: a '.' with no space before or after it never does"
	FAIL_REGEX "%1:" NO_TRACE)
add_repl_test(adt-glued_dot_before_history_reference_hint
	"sat x = 0. sat x = 1.%1"
	"hint: the '.' at 1:21 ends no command"
	FAIL_REGEX "%1:" NO_TRACE)
# Nor does such a '.' end a definition in the specification of a sat or a
# run (tau.tgf definitions, strictdot): f is defined by the equation
# x.a = x.b, not by the term x followed by the commands `a = x.b` and the
# formula. The line has no command before the sat or the run, where the
# parser once took that split.
add_multiline_repl_test(adt-member_path_in_sat_definition
	"%1: F[\r\n]"
	"type P={a:sbf,b:sbf}" "sat f(x:P) := x.a = x.b. ex y (f(y:P) && y.a = 0 && y.b = 1)"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:|tuple-typed")
add_multiline_repl_test(adt-member_path_in_sat_definition_satisfiable
	"%1: T[\r\n]"
	"type P={a:sbf,b:sbf}" "sat f(x:P) := x.a = x.b. ex y (f(y:P) && y.a = 1)"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:|tuple-typed")
# every y with y.a = y.b satisfies f, so o1 is 1
add_multiline_repl_test(adt-member_path_in_run_definition
	"o1\\[0\\] := T"
	"type P={a:sbf,b:sbf}" "o1:tau := out console"
	"run 1 step f(x:P) := x.a = x.b. always (o1[t] = 1 <-> (all y:P (f(y) || y.a != y.b)))"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o1\\[0\\] := F|tuple-typed")

# A stream declared on an earlier line keeps its tuple type: an annotation
# of another tuple type on it is a conflict, as a scalar one is, and not a
# new type for the stream. A name of its own type is no conflict: o[0] is
# the input o.a, so o[0] = 0 is not realizable.
add_multiline_repl_test(adt-stream_annotation_of_another_tuple_type
	"conflicting type annotations for a variable"
	"type K={a:sbf}" "o:K:=in console" "type J={c:sbf}" "realizable o[0]:J=0"
	NO_FAIL_REGEX)
add_multiline_repl_test(adt-stream_annotation_of_an_alias_of_its_type
	"%1: F[\r\n]"
	"type K={a:sbf}" "o:K:=in console" "type Q=K" "realizable o[0]:Q=0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:|conflicting")

# An explicit scalar alias means the scalar, even when the tuple's
# former name has also been declared as that scalar.
add_multiline_repl_test(adt-stream_annotation_scalar_alias
	"conflicting type annotations for a variable"
	"type K={a:sbf}" "o:K:=in console" "type K=bv[8]" "type B=bv[8]"
	"realizable o[0]:B=0"
	FAIL_REGEX "%1:" REQUIRES bv)
add_multiline_repl_test(adt-stream_annotation_redefined_name
	"conflicting type annotations for a variable"
	"type K={a:sbf}" "o:K:=in console" "type K=bv[8]" "realizable o[0]:K=0"
	FAIL_REGEX "%1:" REQUIRES bv)

add_multiline_repl_test(adt-stream_annotation_changed_path
	"conflicting type annotations for a variable"
	"type K={a:sbf}" "o:K:=in console" "type J={b:sbf}" "type K=J"
	"realizable o[0]:J=0"
	FAIL_REGEX "%1:")
add_multiline_repl_test(adt-stream_annotation_changed_member_type
	"conflicting type annotations for a variable"
	"type K={a:sbf}" "o:K:=in console" "type K={a:bv[8]}"
	"realizable o[0]:K=0"
	FAIL_REGEX "%1:" REQUIRES bv)

# A tuple type and a scalar type for one name are refused, as two scalar
# types for one constant are.
add_repl_test(adt-tuple_and_scalar_constant_refused
	"type K={a:sbf}. sat <:c>:K=<:c>:sbf"
	"conflicting type annotations for an uninterpreted constant"
	NO_FAIL_REGEX)
add_repl_test(adt-tuple_and_scalar_constant_refused_in_two_atoms
	"type K={a:sbf}. sat <:c>:K=1 && <:c>:sbf=0"
	"conflicting type annotations for an uninterpreted constant"
	NO_FAIL_REGEX)
add_repl_test(adt-tuple_and_scalar_variable_refused
	"type K={a:sbf}. sat x:K=1 && x:sbf=0"
	"conflicting type annotations for a variable"
	NO_FAIL_REGEX)

# The values solve prints for a tuple read back in a substitution: each
# argument of a command is typed on its own, so {0}:sbf and {0}:bv[1] are
# two constants.
add_repl_test(adt-subst_braced_zero_per_member_type
	"type K={a:sbf,b:bv[1]}. s x:K=0 [x.a/{0}:sbf,x.b/{0}:bv[1]]"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")

# A member of a tuple constant prints as <:c>.a, which reads back as that
# same constant: with %1 it asks for <:c.a> = 0 and <:c.a> = 1.
add_multiline_repl_test(adt-constant_member_reads_back
	"%1: <:c>[.]a:sbf = 0.*%2: F[\r\n]"
	"type K={a:sbf}. n <:c>:K=0" "sat %1 && <:c>.a:sbf = 1"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|Syntax|%3:")

# A member of a tuple prints its type, which its annotation x:K gave: the
# printed text, entered again, is the same formula (untyped, x.a is tau and
# the second command was T).
add_multiline_repl_test(adt-member_prints_its_type
	"%1: x[.]a:bv\\[1\\] = 1.*%2: F[\r\n]"
	"type K={a:bv[1]}. n (x:K != 0)" "sat ex x.a (x.a:bv[1] != 0 && x.a:bv[1] != 1)"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%3:")
# ... and so does the member read back from that text, which is x with the
# member path .a: a reference to the formula prints the same text. Read back,
# it is the same value as the entry, which the history does not store again:
# it prints as %1, and sat of it is F.
add_multiline_repl_test(adt-member_reprints_its_type
	"%1: x[.]a:bv\\[1\\] != 0 && x[.]a:bv\\[1\\] != 1[\r\n].*%1: x[.]a:bv\\[1\\] != 0 && x[.]a:bv\\[1\\] != 1[\r\n].*%2: F[\r\n]"
	"type K={a:bv[1]}. (x:K != 0 && x:K != 1)" "%1" "n %1"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%3:")

# 0:K is the 0 of the tuple type K, broadcast to its members as a bare 0 is;
# the 0 of another tuple type is refused.
add_repl_test(adt-typed_zero_of_tuple_type
	"type K={a:sbf}. sat ex x (x:K=0:K)"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
add_repl_test(adt-typed_zero_of_another_tuple_type_refused
	"type K={a:sbf}. type L={b:sbf}. sat x:K=0:L"
	"the type of the constant differs from the type of the tuple"
	NO_FAIL_REGEX)
# Two constants, one or both annotated with a tuple type: the atom holds in
# every member of the type (it was refused: K is not one of the base types).
add_repl_test(adt-tuple_annotated_constants
	"type K={a:sbf}. sat 0:K=0:K"
	"%1: T(\r|\n|$)"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
add_repl_test(adt-tuple_annotated_constants_differ
	"type K={a:sbf, b:sbf}. sat 0:K=1"
	"%1: F(\r|\n|$)"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
add_repl_test(adt-tuple_annotated_constants_inequality
	"type K={a:sbf}. sat 0:K!=0:K"
	"%1: F(\r|\n|$)"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
add_repl_test(adt-tuple_annotated_constants_inequality_differ
	"type K={a:sbf, b:sbf}. sat 1 != 0:K"
	"%1: T(\r|\n|$)"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
add_repl_test(adt-tuple_annotated_constants_of_other_members
	"type K={a:sbf}. type L={b:sbf}. sat 0:K=0:L"
	"the type of the constant differs from the type of the other constant"
	FAIL_REGEX "%1:")
# The other constant keeps its own annotation: a base type other than the
# member's is still a type conflict, not dropped.
add_repl_test(adt-tuple_annotated_constant_beside_another_base_type
	"type K={a:bv[8]}. sat 0:K=0:sbf"
	"Incompatible type|[Ee]rror"
	FAIL_REGEX "%1:")

# An annotation after a member path types the member: it is accepted when it
# agrees with the member's declared type and refused when it differs.
add_repl_test(adt-member_annotation_agrees
	"type K={a:sbf}. type L={b:K}. sat ex x:L (x.b:K=0)"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
add_repl_test(adt-member_annotation_differs_refused
	"type K={a:sbf}. sat ex x:K (x.a:qlt = 0)"
	"the annotation of a member differs from its declared type"
	NO_FAIL_REGEX)

# An untyped redeclaration of a tuple stream keeps its tuple type: a stream
# keeps the type it was first declared with. Declared as an input and then,
# without a type, as an output, it is a tuple output and no input.
add_repl_test(adt-stream_redeclaration-untyped-run
	"type Point = {a: sbf, b: sbf}. p4:Point := in console. p4 := out console. run 1 step always p4[t] = 0"
	"p4\\[0\\] := \\{ a: \"0\", b: \"0\" \\}"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|unsat|p4\\[0\\] := 0")
# The same for a stream of a simple type: over bv[1] no value but 0 and 1 is
# left. Declared without a type only, the stream has the default type.
add_repl_test(adt-stream_redeclaration-untyped-keeps_bv
	"o : bv[1] := out console. o := out console. sat G (o[t] != 0 && o[t] != 1)"
	": F" REQUIRES bv)
add_repl_test(adt-stream_declaration-untyped-default_type
	"o := out console. sat G (o[t] != 0 && o[t] != 1)" ": T")
add_multiline_repl_test(adt-stream_redeclaration-untyped-defs
	"p5[.]a:untyped := out console"
	"type Point = {a: sbf}"
	"p5:Point := in console"
	"p5 := out console"
	"defs"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|p5[.]a:untyped := in console|p5:Point := out console")

# The constant 0 or 1 on the left of a tuple is broadcast to its members as
# on the right; a constant annotated with a base type is compared with each
# member; another term beside a tuple is refused, on either side.
add_repl_test(adt-constant_on_the_left_of_a_tuple
	"type P = {a:sbf, b:sbf}. n ex x:P (1 = x). sat ex x:P (0 = x && x.a = 1). valid all x:P (0:P = x <-> (x.a = 0 && x.b = 0))"
	"%1: T[\r\n].*%2: F[\r\n].*%3: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2: T|%3: F")
add_repl_test(adt-scalar_typed_constant_beside_a_tuple
	"type P = {a:sbf, b:sbf}. valid all x:P (x = 1:sbf <-> (x.a = 1 && x.b = 1))"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: F")
add_repl_test(adt-term_beside_a_tuple_refused
	"type P = {a:sbf}. sat ex x:P (x = y'). sat ex x:P (y' = x)"
	"a tuple is compared with a tuple of the same members or with 0 or 1[^\r\n]*[(]name=x value=y'[)].*a tuple is compared with a tuple of the same members or with 0 or 1[^\r\n]*[(]name=x value=y'[)]"
	FAIL_REGEX "%[0-9]+:")
# The constant of another tuple type, or of a type with other member types,
# is refused on either side.
add_repl_test(adt-typed_constant_of_another_tuple_type_refused
	"type K = {a:sbf}. type L = {b:sbf}. type M = {a:bv[1]}. sat x:K = 1:L. sat 1:L = x:K. sat x:K = 0:M"
	"the type of the constant differs from the type of the tuple [(]name=1 type name=L[)].*the type of the constant differs from the type of the tuple [(]name=1 type name=L[)].*the type of the constant differs from the type of the tuple [(]name=0 type name=M[)]"
	FAIL_REGEX "%[0-9]+:")
add_repl_test(adt-unknown_member_on_the_right_refused
	"type K = {a:sbf}. sat ex y:K (z = y.c)"
	"unknown member in a tuple type [(]value=y[.]c type name=K expected=a[)]"
	FAIL_REGEX "%[0-9]+:")

# A binder with a member path binds that member: inside it, x.a is not the
# member of the free tuple x, which is 0.
add_repl_test(adt-member_binder
	"type P = {a: sbf, b: sbf}. sat ex x (x:P = 0 && (ex x.a (x.a = 1)))"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: F")
# The binder of one member does not bind the others: x.b stays the free
# member of the tuple and keeps its declared type bv[1], so no value other
# than 0 and 1 fits it and the conjunction is unsatisfiable.
add_repl_test(adt-member_binder_keeps_the_type_of_the_other_members
	"type P = {a: bv[1], b: bv[1]}. sat ex x:P (G(ex x.a (x:P != 1 && x.b != 0 && x.b != 1)))"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: T" REQUIRES bv)
# control: the same shape with one value left for x.b stays satisfiable
add_repl_test(adt-member_binder_other_member_control
	"type P = {a: bv[1], b: bv[1]}. sat ex x:P (G(ex x.a (x:P != 1 && x.b != 0)))"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: F" REQUIRES bv)
add_repl_test(adt-member_binder_unknown_member_refused
	"type P = {a:sbf}. sat x:P = 0 && ex x.c (x.c = 1)"
	"unknown member in a tuple type [(]value=x[.]c type name=P expected=a[)]"
	FAIL_REGEX "%[0-9]+:")
# An alias annotation in the body of a quantifier types its binder.
add_repl_test(adt-alias_annotation_in_a_quantifier_body
	"type B = sbf. sat ex x (x:B = 1)"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: F")

# A definition is a scope of its own: two tuple types for one formal, in its
# head or in its body, are refused, and so is an unknown member in its body.
add_repl_test(adt-definition_formal_annotated_twice_refused
	"type P = {a:sbf}. type Q = {b:sbf}. p(x:P, x:Q) := T. q(x:P) := (x:Q = 0)"
	"conflicting type annotations for a variable [(]name=x type name=Q expected=P[)].*conflicting type annotations for a variable [(]name=x type name=Q expected=P[)]"
	FAIL_REGEX "\\] [pq][(]")
add_repl_test(adt-definition_body_unknown_member_refused
	"type K = {a:sbf}. p(x:K) := (x.c = 0)"
	"unknown member in a tuple type [(]value=x[.]c type name=K expected=a[)]"
	FAIL_REGEX "\\] p[(]")

# The annotation of a member may name an alias of its type; a tuple-valued
# member annotated with a base type or another tuple type is refused.
add_repl_test(adt-member_annotation_alias_agrees
	"type B = sbf. type K = {a:sbf}. sat ex x:K (x.a:B = 1)"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: F|differs")
add_repl_test(adt-tuple_member_annotation_differs_refused
	"type K = {a:sbf}. type J = {c:sbf}. type L = {b:K}. sat ex x:L (x.b:sbf = 0). sat ex x:L (x.b:J = 0)"
	"the annotation of a member differs from its declared type [(]value=x[.]b type name=sbf expected=a tuple of x[.]b[.]a[)].*the annotation of a member differs from its declared type [(]value=x[.]b type name=J expected=a tuple of x[.]b[.]a[)]"
	FAIL_REGEX "%[0-9]+:")

# A tuple argument whose members have other types than the ones its
# definition was read with is refused.
add_multiline_repl_test(adt-definition_member_of_another_type_refused
	"a tuple argument does not have the members its definition was read with"
	"type K={a:sbf,b:sbf}" "f(x:K):sbf := (x.a)" "type K={a:bv[1],b:sbf}" "valid (f(x:K)=x.a)"
	FAIL_REGEX "%[0-9]+:")

# In a session that declares no type, a member path on an uninterpreted
# constant names the constant of that member: one constant per member.
add_repl_test(adt-constant_members_without_types
	"sat (<:c>.a:sbf = 0 && <:c>.b:sbf = 1). sat (<:c>.a:sbf = 0 && <:c>.a:sbf = 1)"
	"%1: T[\r\n].*%2: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: F|%2: T")

# A definition that names a type no earlier line declared is refused when it
# is entered: the stored definition would keep the name, and its calls fail.
# Declared first, the alias is read as its type.
add_repl_test(adt-definition_with_a_type_declared_later_refused
	"invb(u):octet := u'. type octet = bv[8]"
	"Definition names a type that is neither declared nor one of"
	FAIL_REGEX "\\[1\\] invb")
add_repl_test(adt-definition_with_a_type_declared_before
	"type octet = bv[8]. invb(u):octet := u'. n invb({1}:bv[8])"
	"%1: [{] 254 [}]:bv\\[8\\]" REQUIRES bv)
# A stream declared with a type no earlier line declared is refused at the
# declaration (adt-stream_of_an_undeclared_alias_type), so declaring the type
# afterwards flattens nothing the session kept under that name: the stored
# definitions, whose heads type inference wrapped, answer as written and the
# session goes on. The flattening of a stored definition's head looks below
# those wrappers (adt_flatten_rewrite_rec_relation and the record of its
# formals), so a path that flattens a stored definition again reads its
# symbol, not a wrapper.
add_multiline_repl_test(adt-stored_definition_flattened_with_a_later_type
	"Definitions:[\r\n]+ +\\[1\\] f[(]x[)] := [(]x = 0[)][.][\r\n]+ +\\[2\\] g[(]x[)] := x'"
	"i:K := in console" "type K = sbf" "f(x) := x = 0" "g(x) := x'"
	"valid all y (f(y) -> y = 0)" "defs"
	FAIL_REGEX "ssertion|Segmentation|terminate called|%[0-9]+: F")
# Control: with the type declared before the stream, the stored stream is
# already flattened, and the stored definitions answer as written.
add_multiline_repl_test(adt-stored_definition_with_a_type_declared_first
	"%[0-9]+: T"
	"type K = sbf" "i:K := in console" "f(x) := x = 0" "g(x) := x'"
	"valid all y (f(y) -> y = 0)"
	FAIL_REGEX "ssertion|Segmentation|terminate called|%[0-9]+: F")

# A cast names a declared type alias as an annotation does, and means its
# base type: the cast is not refused as an unknown type.
add_repl_test(adt-cast_to_a_type_alias
	"type A = bv[8]. sat ((A) <:x>:bv[4]) = {3}:bv[8]"
	"%1: T"
	FAIL_REGEX "unknown type in cast|%1: F" REQUIRES bv)
# the alias casts to its base type's width: 16 does not fit in 4 bits
add_repl_test(adt-cast_to_a_type_alias_keeps_the_width
	"type A = bv[8]. sat ((A) <:x>:bv[4]) = {16}:bv[8]"
	"%1: F"
	FAIL_REGEX "unknown type in cast|%1: T" REQUIRES bv)
# control: the same cast written with the base type keeps its answer
add_repl_test(adt-cast_to_the_base_type_of_an_alias
	"type A = bv[8]. sat ((bv[8]) <:x>:bv[4]) = {3}:bv[8]"
	"%1: T"
	FAIL_REGEX "unknown type in cast|%1: F" REQUIRES bv)

# An alias on a constant, on 1 or 0, and in a cast rewrites to its base type,
# so the annotated variable and the constant agree.
add_repl_test(adt-alias_constant_sat
	"type Amount = bv[24]. sat ex x:Amount (x > {1000}:Amount)"
	": T" FLAGS --charvar=false REQUIRES bv)
add_repl_test(adt-alias_constant_unsat
	"type Amount = bv[24]. unsat ex x:Amount (x > {1000}:Amount && x < {5}:Amount)"
	": T" FLAGS --charvar=false REQUIRES bv)
add_repl_test(adt-alias_constant_tuple_member
	"type Amount = bv[24]. type T2 = {amount: Amount}. sat ex x:T2 (x.amount > {1000}:Amount)"
	": T" FLAGS --charvar=false REQUIRES bv)
add_repl_test(adt-alias_constant_chain
	"type A = bv[8]. type B = A. sat ex x:B (x > {10}:B)"
	": T" FLAGS --charvar=false REQUIRES bv)
add_repl_test(adt-alias_one
	"type Amount = bv[24]. sat ex x:Amount (x = 1:Amount)"
	": T" FLAGS --charvar=false REQUIRES bv)
add_repl_test(adt-alias_cast
	"type Wide = bv[16]. sat ex x:bv[8] ((Wide) x = {5}:Wide)"
	": T" FLAGS --charvar=false REQUIRES bv)
add_repl_test(adt-alias_constant_solve
	"type Amount = bv[24]. solve x:Amount = {5}:Amount"
	"x := \\{ 5 \\}:bv\\[24\\]" FLAGS --charvar=false REQUIRES bv)
add_repl_test(adt-alias_constant_function
	"type Amount = bv[24]. f(a:Amount) := a + {1}:Amount. sat ex x:Amount (f(x) > {1}:Amount)"
	": T" FLAGS --charvar=false REQUIRES bv)
add_repl_test(adt-tuple_cast_rejected
	"type P = {a: sbf, b: sbf}. sat ex x:sbf ((P) x = 0)"
	"a cast of a tuple type is not implemented \\(name=P\\)" NO_FAIL_REGEX
	FLAGS --charvar=false)

# A stream declared with a type no one declared yet is refused, naming the
# type, rather than kept under that name: once a later line declared it, the
# stream's recorded type and its reread definition disagreed, and every
# formula reading the stream failed inference.
add_multiline_repl_test(adt-stream_of_an_undeclared_alias_type
	"unknown type in stream declaration"
	"i:K := in console"
	"type K = sbf"
	"n always i[t] = 0"
	FAIL_REGEX "Incompatible type information|\\[1\\] i:K := in console")
add_multiline_repl_test(adt-stream_of_an_undeclared_tuple_type
	"unknown type in stream declaration"
	"o:K := out console"
	"type K = {a: sbf}"
	"n always o[t] = 0"
	FAIL_REGEX "Incompatible type information|\\[1\\] o:K := out console")
# control: the type declared first, the stream reads as its alias target
add_multiline_repl_test(adt-stream_of_an_alias_type_declared_first
	"always i\\[t\\]:sbf = 0"
	"type K = sbf"
	"i:K := in console"
	"n always i[t] = 0")
# A type whose every member names the type before it twice has twice as many
# leaves at each level: the last of 40 levels has 2^41. The flat member list
# is built the first time the line that uses it is read. Its size is counted
# from the members' types before, and a line whose list no memory can hold is
# refused at once, with a time limit or without one.
set(_nested "type N0 = {a: sbf, b: sbf}.")
foreach(_i RANGE 1 40)
	math(EXPR _prev "${_i} - 1")
	string(APPEND _nested " type N${_i} = {a: N${_prev}, b: N${_prev}}.")
endforeach()
add_repl_test(adt-nested_type_no_memory_holds
	"${_nested} sat ex x:N40 (x != 0)"
	"the machine ran out of memory" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN|time limit" TIMEOUT 60)
add_repl_test(adt-nested_type_no_memory_holds_under_a_time_limit
	"${_nested} sat ex x:N40 (x != 0)"
	"the machine ran out of memory" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN|time limit" TIMEOUT 60
	FLAGS --time-limit 2)
# The same shape, three levels deep (16 leaves), keeps its answer under the
# same limit.
add_repl_test(adt-nested_type_small_keeps_answer
	"type N0 = {a: sbf, b: sbf}. type N1 = {a: N0, b: N0}. type N2 = {a: N1, b: N1}. type N3 = {a: N2, b: N2}. sat ex x:N3 (x != 0)"
	"%[0-9]+: T" NO_TRACE
	FAIL_REGEX "limit reached|UNKNOWN" TIMEOUT 60
	FLAGS --time-limit 30)
# The flattening of a chain of nested quantifiers walked the body of every
# quantifier again, and copied the names its enclosing quantifiers bind and
# the scopes of the chain at each level, so 2000 levels cost billions of
# steps before any limit was checked, and a declared type is enough to run
# them. The walk answers the limits of the command (here 1 s) as the tree
# store does; a chain the limit allows is answered, so either answer passes
# and only a command that runs on past the timeout of the case fails.
set(_chain "")
foreach(_i RANGE 1 2000)
	string(APPEND _chain "ex x${_i} ")
endforeach()
add_repl_test(adt-deep_quantifier_chain_answers_time_limit
	"type P = {a: sbf}. sat ${_chain}(x1 = x2000)"
	"time limit reached|%[0-9]+: T" NO_TRACE
	FAIL_REGEX "UNKNOWN" TIMEOUT 60
	FLAGS --time-limit 1)
# control: a short chain over the same declared type keeps its answer
add_repl_test(adt-short_quantifier_chain_keeps_answer
	"type P = {a: sbf}. sat ex x1 ex x2 ex x3 (x1 = x3)"
	"%[0-9]+: T" NO_TRACE
	FAIL_REGEX "limit reached|UNKNOWN" TIMEOUT 60
	FLAGS --time-limit 30)

# A chain of aliases that each name the type declared after it is resolved
# from its first name down, one level per type. The chain is as long as the
# user writes it, so the resolution must not take a native stack frame per
# type: 40000 types used to end the process with a segmentation fault instead
# of an answer. The registry of 40000 types is resolved in test_adt_types ("a
# long alias chain declared in reverse resolves to its base"): through the
# REPL each declaration is a command of its own, read and typed with the
# types declared before it, which takes the session a minute and more per
# thousand types in an unoptimized build. Here a chain of 400 is declared
# and asked in one session. The types go in on one line through stdin, as the line is
# longer than an argument of a command.
add_raw_repl_test(adt-alias_chain_declared_in_reverse_answers
	"{ i=0; while [ $i -lt 400 ]; do printf 'type t%d = t%d. ' $i $((i + 1)); i=$((i + 1)); done; printf 'type t400 = sbf. sat ex x:t0 (x = 0)\\nq\\n'; } | ${TAU_RUN} -X 2>&1"
	"%1: T" TIMEOUT 300
	FAIL_REGEX "Error|UNKNOWN|%1: F|Segmentation|Aborted")
# The same chain, short: the answer is the same.
add_repl_test(adt-alias_chain_declared_in_reverse_short_keeps_answer
	"type t0 = t1. type t1 = t2. type t2 = t3. type t3 = sbf. sat ex x:t0 (x = 0)"
	"%1: T" FAIL_REGEX "Error|UNKNOWN|%1: F")
# A cycle is still refused, now found by the walk's own stack of types being
# resolved.
add_repl_test(adt-alias_cycle_is_still_refused
	"type a = b. type b = c. type c = a. sat ex x:a (x = 0)"
	"cyclic type definition" NO_FAIL_REGEX)
# Nested tuples declared in reverse keep their members: the flat list walks
# the links without recursion.
add_repl_test(adt-nested_tuples_declared_in_reverse_keep_answer
	"type T0 = {m: T1}. type T1 = {m: T2}. type T2 = {m: sbf}. sat ex x:T0 (x != 0)"
	"%1: T" FAIL_REGEX "Error|UNKNOWN|%1: F")

# A member access finds its leaves through an index of the type's flat list
# by path, and a definition's scope is pushed on the shared scope stack
# instead of copying every frame. Both are speed only: a spec with many
# member accesses over a type of 128 leaves keeps its answer. The cost is
# polynomial and small at any size a case can run, so no time bound tells the
# old scan from the index; the case checks the answers the index gives and
# bounds the run with a generous timeout.
set(_idx "type M0 = {a: sbf, b: sbf}.")
foreach(_i RANGE 1 6)
	math(EXPR _prev "${_i} - 1")
	string(APPEND _idx " type M${_i} = {a: M${_prev}, b: M${_prev}}.")
endforeach()
set(_accesses "")
foreach(_i RANGE 1 150)
	string(APPEND _accesses " && x.a.b.a.b.a.b.a = 0 && x.b.a.b.a.b.a.b = 0")
endforeach()
add_repl_test(adt-many_member_accesses_keep_answer
	"${_idx} sat ex x (x:M6 = 0${_accesses})"
	"%1: T" NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|%1: F" TIMEOUT 120)
# control: a partial path and a full path of the same type still resolve
# against each other (the leaves below x.a against those below x.b)
add_repl_test(adt-member_prefix_equality_keeps_answer
	"${_idx} sat ex x (x:M6 = 0 && x.a.b.a = x.b.a.b)"
	"%1: T" NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|%1: F" TIMEOUT 120)
# control: a path no leaf of the type has is still refused
add_repl_test(adt-member_prefix_unknown_is_refused
	"${_idx} sat x:M6 = 0 && x.a.b.c = 0"
	"unknown member in a tuple type" NO_FAIL_REGEX)

# A quantifier over a capture binder, with a type declared, is rebuilt with
# its capture as the binder; the answer is the one the same line gives with
# no type declared. It reads stdin so that the shell does not expand $c.
add_multiline_repl_test(adt-capture_binder_with_a_declared_type
	"%1: T[\r\n]"
	STDIN "type T = {a: sbf}. n ex $c $c = 0\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|Assert|Abort|%1: F|%2:")

# The fixed point of a recurrence over a member (demo_4.3): qz[1] is qz[0],
# so qz(p.a) is p.a = 0. After a line that asked qz[3](p.a), the fixed point
# was refused as a call that comes back to itself: a rule applied to a
# step with no call left only rebuilds it, and that rebuild was read as a
# change that came back to a form reached before. The lines are separate,
# as in the demo: chained with '.' on one line, the second was answered.
# Both lines give p.a = 0, which the history holds once: the second prints
# as %1 again.
add_multiline_repl_test(adt-fixed_point_over_a_member_after_an_indexed_call
	"%1: p\\.a:sbf = 0[\r\n].*%1: p\\.a:sbf = 0[\r\n]"
	STDIN "qz[0](x) := (x:sbf = 0)\\nqz[n](x) := qz[n-1](x) && (x:sbf != 1)\\ntype Point = {a: sbf, b: sbf}.\\nn (p:Point = p) && qz[3](p.a)\\nn (p:Point = p) && qz(p.a)\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|comes back to itself|%2:")
# The same over a plain variable.
add_multiline_repl_test(adt-fixed_point_after_an_indexed_call
	"%1: y:sbf = 0[\r\n].*%1: y:sbf = 0[\r\n]"
	STDIN "qz[0](x) := (x:sbf = 0)\\nqz[n](x) := qz[n-1](x) && (x:sbf != 1)\\nn (y:sbf = y) && qz[3](y)\\nn (y:sbf = y) && qz(y)\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|comes back to itself|%2:")

# A member path on a stream of no tuple type (`o[t].a`) is the printed form of
# a flattened member of a tuple stream, so it names the stream `o.a`, apart
# from `o`, at a relative time as at a fixed one. The path was lost on the way
# (canonize drops all but the stream's name and offset), and `o[t].a` and
# `o[t]` were one stream.
add_repl_test(adt-stream_member_path_relative_time_is_its_own_stream
	"sat always (o[t].a = 1 && o[t] = 0)"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: F|%2:" NO_TRACE)
# The path is kept on the stream of the answer, with the type.
add_repl_test(adt-stream_member_path_relative_time_is_printed
	"normalize always (o[t].a:sbf = 1)"
	"%1: always o\\[t\\]\\.a"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o\\[t\\]:sbf" NO_TRACE)
# One member, one stream: it cannot be 1 and 0 at once.
add_repl_test(adt-stream_member_path_relative_time_one_stream
	"sat always (o[t].a:sbf = 1 && o[t].a:sbf = 0)"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: T" NO_TRACE)
# At a fixed time the two are two streams as well.
add_repl_test(adt-stream_member_path_fixed_time_is_its_own_stream
	"sat (o[0].a = 1 && o[0] = 0)"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: F|%2:" NO_TRACE)
# The same with the stream declared with a type that has no members: the
# path names a stream of its own at a relative time too (it was dropped
# there, and the specification read o[t] = 1 && o[t] = 0).
add_repl_test(adt-declared_scalar_stream_member_path_relative_time
	"o : sbf := out console. sat always (o[t].a = 1 && o[t] = 0)"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: F" NO_TRACE)
# A stream of a tuple type keeps its member as before.
add_repl_test(adt-tuple_stream_member_relative_time
	"type P = {a: sbf}. o : P := out console. normalize always (o[t].a = 1)"
	"%1: always o\\[t\\]\\.a"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}" NO_TRACE)

# A call that gives a definition the wrong number of arguments says so; a
# tuple argument is passed as one argument per member, so with one in the
# call the count differs from the one written.
add_repl_test(adt-tuple_argument_to_scalar_parameters_counts_members
	"type Point = {a: sbf, b: sbf}. o : Point := out console. i : Point := in console. h(x:sbf, y:sbf) := x = y. sat always (h(o[t], i[t]))"
	"takes 2 argument\\(s\\), the call gives 4 \\(a tuple argument is passed as one argument per member\\)"
	NO_TRACE)
add_repl_test(adt-wrong_argument_count_named
	"h(x:sbf, y:sbf) := x = y. sat h(o1[0]:sbf)"
	"takes 2 argument\\(s\\), the call gives 1 \\(value="
	FAIL_REGEX "tuple argument" NO_TRACE)

# A member read at a fixed step beside a member read at step t, under a
# temporal operator: the decision keeps a copy of the member at the fixed
# step. The answers are those of the same formulas over two plain bv[1]
# streams.
set(_adt_pair "type P = {a: bv[1], b: bv[1]}. o : P := out console.")
add_repl_test(adt-member_at_a_fixed_step_beside_step_t
	"${_adt_pair} realizable (G F (o[t].a = o[1].b))"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: F" NO_TRACE
	REQUIRES bv ltlsynt)
# o.a is 0 from step 1 on and o[1].b is 1, so they are equal at step 0 at most
add_repl_test(adt-member_at_a_fixed_step_never_equal_again
	"${_adt_pair} realizable (G F (o[t].a = o[1].b) && o[1].b = 1 && G ([t >= 1] -> o[t].a = 0))"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: T" NO_TRACE
	REQUIRES bv ltlsynt)
# a member of a member
add_repl_test(adt-nested_member_at_a_fixed_step_beside_step_t
	"type Q = {c: bv[1]}. type P = {a: bv[1], q: Q}. o : P := out console. realizable (G F (o[t].a = o[1].q.c) && o[1].q.c = 1 && G ([t >= 1] -> o[t].a = 0))"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: T" NO_TRACE
	REQUIRES bv ltlsynt)
# o.b and o_b are two streams, and so are the copies of their step 1
add_repl_test(adt-member_and_a_stream_named_alike_at_a_fixed_step
	"${_adt_pair} o_b : bv[1] := out console. realizable (G F (o[t].a = o[1].b) && G F (o[t].a = o_b[1]) && o[1].b = 1 && o_b[1] = 0)"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: F" NO_TRACE
	REQUIRES bv ltlsynt)
# The run plays it: o.b is 1 at step 1, o.a is 0 until step 1 and then
# equal to that 1 at some step, at every step from 2 on by the last clause.
add_repl_test(adt-run_member_at_a_fixed_step_beside_step_t
	"${_adt_pair} run 3 steps (o[1].b = 1 && G ([t <= 1] -> o[t].a = 0) && F ([t >= 2] && o[t].a = o[1].b) && G ([t >= 2] -> o[t].a = 1))"
	"o\\[1\\] := { a: \"0\", b: \"1\" }.*o\\[2\\] := { a: \"1\", b: \"[01]\" }"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}" NO_TRACE
	REQUIRES bv ltlsynt)

# An update of a run can be the first to name a member of a declared tuple
# stream. It holds from the next step on: the tuple input is read and its
# member copied, and a tuple output is written with the values asked for,
# beside the members the specification already constrains.
set(_adt_upd "upd : tau := in console. o1 : bv[1] := out console. type P = {a: bv[1], b: bv[1]}")
add_multiline_repl_test(adt-update_names_a_tuple_input_first
	"o1\\[0\\] +:= 0.*o1\\[1\\] +:= 1.*o1\\[2\\] +:= 0"
	REQUIRES bv
	STDIN "${_adt_upd}. i : P := in console. run 3 steps G (u[t] = upd[t]) && G (o1[t] = 0).\\nG (o1[t] = i[t].a)\\n{ a: \"1\", b: \"0\" }\\nF\\n{ a: \"0\", b: \"1\" }\\nF\\nq\\n")
add_multiline_repl_test(adt-update_names_a_tuple_output_first
	"o\\[1\\] +:= \\{ a: \"1\", b: \"1\" \\}.*o\\[2\\] +:= \\{ a: \"1\", b: \"1\" \\}"
	REQUIRES bv
	STDIN "${_adt_upd}. o : P := out console. run 3 steps G (u[t] = upd[t]) && G (o1[t] = 0).\\nG (o[t].a = 1 && o[t].b = 1)\\nF\\nF\\nq\\n")
add_multiline_repl_test(adt-update_names_another_member_of_a_tuple_output
	"o\\[1\\] +:= \\{ a: \"0\", b: \"1\" \\}.*o\\[2\\] +:= \\{ a: \"0\", b: \"1\" \\}"
	REQUIRES bv
	STDIN "${_adt_upd}. o : P := out console. run 3 steps G (u[t] = upd[t]) && G (o[t].a = 0).\\nG (o[t].b = 1)\\nF\\nF\\nq\\n")
