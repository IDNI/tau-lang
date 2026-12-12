#!/usr/bin/env bash
# The outputs `tau <spec file>` prints on the lines of an input file, against
# those of `run` of the same spec in the REPL. The statements of the spec
# file before its last, its definitions, each ending with a `.` at the end of
# a line, are REPL commands of their own, and its last statement is the
# formula `run` gets. Ends with "SAME: <n> outputs" when both print the same
# lines, and with a diff otherwise.
# Usage: check_entry_parity.sh <tau> <spec.tau> <spec.in>
set -u

TAU="${1:?usage: check_entry_parity.sh <tau> <spec.tau> <spec.in>}"
SPEC="${2:?}"
IN="${3:?}"
outputs() { grep -ao 'o[0-9]*\[[0-9]*\] := .*'; }

file=$("$TAU" --color false "$SPEC" < "$IN" 2>/dev/null | outputs)
lines=$(grep -c '' "$SPEC")
cut_at=$(head -n "$((lines - 1))" "$SPEC" | grep -n '\.[[:space:]]*$' \
	| tail -n 1 | cut -d: -f1)
cut_at=${cut_at:-0}
defs=$(head -n "$cut_at" "$SPEC")
formula=$(tail -n "+$((cut_at + 1))" "$SPEC" | tr '\n' ' ' | sed 's/[. ]*$//')
repl=$( { [ -n "$defs" ] && printf '%s\n' "$defs"
	printf 'run %s.\n' "$formula"; cat "$IN"; printf 'q\nq\n'; } \
	| "$TAU" -X --color false 2>&1 | outputs)

if [ -n "$file" ] && [ "$file" = "$repl" ]; then
	echo "SAME: $(printf '%s\n' "$file" | wc -l) outputs"
else
	diff <(printf '%s\n' "$file") <(printf '%s\n' "$repl")
	echo "DIFFERENT"
fi
