# Parsimony with auxiliary streams (21 Dec 2026: "we must be
# parsimonious with them. if we can make a splitter using existing stream
# without a new stream, we should do that").
#
# The split of a nonzero value E of type tau (tau_ba.tmpl.h splitter())
# first tests the output streams E already reads: in the order of (name,
# type), at most 4 streams, the candidate E & { always o[t]:T = c }:tau for
# c = 0, 1 and, for an atomless T other than tau, T's own split of 1; the
# first candidate with C != 0 and E & C' != 0 is the split. Only when none
# is proper (E fixes every output it reads, or reads none, as 1) is the
# fresh `{ always o__split<n>[t]:tau = 0 }:tau` used.
#
# The solver's answer to `x != 0 && x < E` is a split of E (or E without
# it), so the printed x shows which stream the split tests.
#
# The hidden streams of the compile of a union or a complement (w_ps...)
# only decide realizability (21 Dec 2026: "the aux streams are only
# used when deciding realizability, not during ba normalization"): no
# value, normalized, printed, solved or run, names one.
#
# Written 21 Dec 2026, expectations derived by hand; NOT RUN (no build).

include(add_repl_test)

set(_asp_fail "rror|ssert|Segmentation|Aborted|UNKNOWN|no solution")

# --- 1. a split over a stream the value reads --------------------------------
# E = {always o1 != 0} (sbf). o1 = 0: E & D is 0. o1 = 1: E & D is the
# programs writing 1 on o1 (nonzero), and E & D' holds the programs writing
# x1 there (nonzero): so the split tests o1, no new stream.
add_repl_test(aux_stream_parsimony-split_tests_a_free_sbf_output
	"solve x:tau != 0 && x < {always o1[t]:sbf != 0}:tau"
	"x := [^\n]*o1\\[t\\]:sbf"
	FAIL_REGEX "o__split|${_asp_fail}" REQUIRES ltlsynt sbf)
# the part the split finds is strictly between 0 and E, by hand: decided
# by the algebra's own tests
add_repl_test(aux_stream_parsimony-the_part_over_o1_is_proper
	"sat {always o1[t]:sbf != 0}:tau & {always o1[t]:sbf = 1}:tau != 0 && {always o1[t]:sbf != 0}:tau & {always o1[t]:sbf = 1}:tau' != 0"
	"%1: T[\r\n]"
	FAIL_REGEX "%1: F|${_asp_fail}" REQUIRES ltlsynt sbf)
# a tau-typed output: o1 = 0 gives 0; o1 = 1 (every program) is a proper
# part, as o1 can hold a value strictly between 0 and 1
add_repl_test(aux_stream_parsimony-split_tests_a_free_tau_output
	"solve x:tau != 0 && x < {always o1[t]:tau != 0}:tau"
	"x := [^\n]*o1\\[t\\]:tau"
	FAIL_REGEX "o__split|${_asp_fail}" REQUIRES ltlsynt)
# o1 is fixed (0), o2 only kept nonzero: the o1 tests give E itself and
# 0; o2 = 1 splits E
add_repl_test(aux_stream_parsimony-split_skips_a_fixed_stream
	"solve x:tau != 0 && x < {always (o1[t]:sbf = 0 && o2[t]:sbf != 0)}:tau"
	"x := [^\n]*o2\\[t\\]:sbf"
	FAIL_REGEX "o__split|${_asp_fail}" REQUIRES ltlsynt sbf)
# o1 is neither 0 nor 1: both tests give 0; sbf's own split of 1 (x1) is a
# value E allows and not the only one, so it splits E
add_repl_test(aux_stream_parsimony-split_uses_the_type_own_split
	"solve x:tau != 0 && x < {always (o1[t]:sbf != 0 && o1[t]:sbf != 1)}:tau"
	"x := [^\n]*o1\\[t\\]:sbf"
	FAIL_REGEX "o__split|${_asp_fail}" REQUIRES ltlsynt sbf)
# a value that reads an input and leaves o1 partly free: o1 = 0 cannot be
# kept with o1 = i1 || o1 = 1 on every input (0); o1 = 1 always meets it,
# and o1 = i1 meets it without writing 1 always: a proper part over o1
add_repl_test(aux_stream_parsimony-split_of_an_input_reading_value
	"solve x:tau != 0 && x < {always (o1[t]:sbf = i1[t]:sbf || o1[t]:sbf = 1)}:tau"
	"x := [^\n]*i1\\[t\\]:sbf"
	FAIL_REGEX "o__split|${_asp_fail}" REQUIRES ltlsynt sbf)
# a stream the engine once used is an ordinary stream: a value that keeps
# o__split1 (sbf) nonzero is split on o__split1 itself, no o__split2
add_repl_test(aux_stream_parsimony-split_reuses_an_o__split_stream
	"solve x:tau != 0 && x < {always o__split1[t]:sbf != 0}:tau"
	"x := [^\n]*o__split1\\[t\\]:sbf"
	FAIL_REGEX "o__split2|o__split1\\[t\\]:tau|${_asp_fail}"
	REQUIRES ltlsynt sbf)

# --- 2. the fresh stream when no stream the value reads serves --------------
# o1 = i1: every program of E writes the input on o1, so o1 = 0 and o1 = 1
# each fail on some input (0): no test of o1 splits E, and o__split1 does
add_repl_test(aux_stream_parsimony-split_needs_a_fresh_stream
	"solve x:tau != 0 && x < {always o1[t]:bv[1] = i1[t]:bv[1]}:tau"
	"x := [^\n]*o__split1\\[t\\]:tau"
	FAIL_REGEX "o__split[02-9]|${_asp_fail}" REQUIRES ltlsynt)
# 1 reads no stream: its split is the fresh guard alone
add_repl_test(aux_stream_parsimony-split_of_one_is_the_fresh_guard
	"solve x:tau != 0 && x != 1"
	"x := [^\n]*o__split1\\[t\\]:tau"
	FAIL_REGEX "o__split[02-9]|${_asp_fail}")

# --- 3. no hidden stream enters a value --------------------------------------
# The split of a union over inputs (decided with a selector stream) tests
# o1, which E leaves free: E & {always o1 = 0} keeps the programs o2 = i1,
# and E & {always o1 = 0}' the program o1 = i1. The value is printed as a
# term over the literals: no w_ps, no o__split.
add_repl_test(aux_stream_parsimony-split_of_a_union_names_no_hidden_stream
	"solve x:tau != 0 && x < {always o1[t]:bv[1] = i1[t]:bv[1]}:tau | {always o2[t]:bv[1] = i1[t]:bv[1]}:tau"
	"x := [^\n]*o1\\[t\\]:bv\\[1\\]"
	FAIL_REGEX "w_ps|o__split|${_asp_fail}" REQUIRES ltlsynt)
# The complement of A = {always o1 = i1} (decided with predictions of i1):
# the programs writing 0 on o1 are not in A, so A' & {always o1 = 0} is
# nonzero, and A' without them holds the program writing 1 on o1
add_repl_test(aux_stream_parsimony-split_of_a_complement_names_no_hidden_stream
	"solve x:tau != 0 && x < {always o1[t]:bv[1] = i1[t]:bv[1]}:tau'"
	"x := [^\n]*o1\\[t\\]:bv\\[1\\]"
	FAIL_REGEX "w_ps|o__split|${_asp_fail}" REQUIRES ltlsynt)
# a run's output that is a union of two input-reading values prints the
# union of the literals, never a compiled specification
add_multiline_repl_test(aux_stream_parsimony-run_value_union_names_no_hidden_stream
	"o1\\[0\\] := [^\n]*[|]"
	STDIN "run 1 steps G(o1[t]:tau = (i1[t]:tau | i2[t]:tau))\\n{ always o5[t]:bv[1] = i5[t]:bv[1] }:tau\\n{ always o6[t]:bv[1] = i5[t]:bv[1] }:tau'\\nq\\nq\\n"
	FAIL_REGEX "w_ps|o1\\[0\\] := (T|F)[\r\n]|${_asp_fail}"
	REQUIRES ltlsynt)
# an update that is a union is revised with a hidden selector (compiled at
# the update), which no output prints
add_multiline_repl_test(aux_stream_parsimony-union_update_prints_no_hidden_stream
	"o1\\[1\\] := 1[\r\n]"
	STDIN "run 2 steps G(u[t] = i1[t] && o1[t]:bv[1] = 1).\\n{ always o1[t]:bv[1] = 0 }:tau | { always o2[t]:bv[1] = 0 }:tau\\nF\\nq\\nq\\n"
	FAIL_REGEX "w_ps[^\n]*:=|${_asp_fail}"
	REQUIRES ltlsynt bv)
