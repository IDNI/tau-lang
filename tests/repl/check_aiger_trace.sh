#!/usr/bin/env bash
# check_aiger_trace.sh <circuit.aag> <from> <out>=<in> <in>=<bits>...
#
# Plays an ASCII AIGER circuit (`aag`) and checks one output against one
# input: at every step s >= <from>, output <out> must equal input <in>.
# Each <in>=<bits> gives an input stream by its name in the circuit's symbol
# table, one 0/1 character per step; all streams have the same length, and
# every input of the circuit must be given. Latches start at their initial
# value (0 when the circuit gives none).
#
# Prints exactly one line:
#   `ok <out>=<in> from step <from> on <n> steps`, or
#   `wrong at step <s>: <out>=<v> <in>=<w> (outputs <trace>)`, or
#   `error: <reason>`.
set -u
aag="$1"; from="$2"; rel="$3"
shift 3
awk -v from="$from" -v rel="$rel" -v streams="$*" '
function lit(l) { return (l % 2) ? 1 - val[l - l % 2] : val[l] }
NR == 1 {
	if ($1 != "aag") { print "error: not an ASCII AIGER file"; bad = 1; exit 1 }
	M = $2; I = $3; L = $4; O = $5; A = $6; next
}
!bad {
	k = NR - 2
	if (k < I) { in_lit[k] = $1; next }
	k -= I
	if (k < L) { la_lit[k] = $1; la_next[k] = $2; la_init[k] = (NF > 2) ? $3 : 0; next }
	k -= L
	if (k < O) { out_lit[k] = $1; next }
	k -= O
	if (k < A) { and_lhs[k] = $1; and_r0[k] = $2; and_r1[k] = $3; next }
	if ($1 ~ /^i[0-9]+$/) { in_name[substr($1, 2) + 0] = $2; next }
	if ($1 ~ /^o[0-9]+$/) { out_name[substr($1, 2) + 0] = $2; next }
}
END {
	if (bad) exit 1
	split(rel, rp, "=")
	want_out = rp[1]; want_in = rp[2]
	n = split(streams, sv, " ")
	len = -1
	for (j = 1; j <= n; ++j) {
		split(sv[j], kv, "=")
		bits[kv[1]] = kv[2]
		if (len < 0) len = length(kv[2])
		else if (length(kv[2]) != len) { print "error: streams of different lengths"; exit 1 }
	}
	if (!(want_in in bits)) { print "error: no steps for " want_in; exit 1 }
	for (j = 0; j < I; ++j)
		if (!(in_name[j] in bits)) { print "error: no steps for circuit input " in_name[j]; exit 1 }
	oi = -1
	for (j = 0; j < O; ++j) if (out_name[j] == want_out) oi = j
	if (oi < 0) { print "error: the circuit has no output " want_out; exit 1 }
	val[0] = 0
	for (j = 0; j < L; ++j) {
		if (la_init[j] != 0 && la_init[j] != 1) { print "error: latch without a fixed initial value"; exit 1 }
		val[la_lit[j]] = la_init[j]
	}
	trace = ""; first_wrong = -1
	for (s = 0; s < len; ++s) {
		for (j = 0; j < I; ++j) val[in_lit[j]] = substr(bits[in_name[j]], s + 1, 1) + 0
		# the gates in any order: A rounds reach every depth
		for (round = 0; round <= A; ++round)
			for (j = 0; j < A; ++j)
				val[and_lhs[j]] = lit(and_r0[j]) * lit(and_r1[j])
		o = lit(out_lit[oi]); w = substr(bits[want_in], s + 1, 1) + 0
		trace = trace o
		if (s >= from && o != w && first_wrong < 0) { first_wrong = s; fo = o; fw = w }
		for (j = 0; j < L; ++j) nxt[j] = lit(la_next[j])
		for (j = 0; j < L; ++j) val[la_lit[j]] = nxt[j]
	}
	if (first_wrong >= 0)
		print "wrong at step " first_wrong ": " want_out "=" fo " " want_in "=" fw " (outputs " trace ")"
	else
		print "ok " want_out "=" want_in " from step " from " on " len " steps"
}' "$aag"
