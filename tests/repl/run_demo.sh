#!/usr/bin/env bash
# Pipes a demo into tau the way demos/run.sh does, without its pauses. A demo
# writes its output streams under /tmp, which here is a folder of its own, so
# demos in parallel do not share a file. Prints DEMO-END when tau exits 0.
# Usage: run_demo.sh <tau-binary> <demo-file> [tau options...]
# (the ctest cases pass --error-quits, so a demo stops at its first error)
set -u
set -o pipefail

TAU="${1:?usage: run_demo.sh <tau-binary> <demo-file>}"
DEMO="${2:?usage: run_demo.sh <tau-binary> <demo-file>}"
shift 2

SCRATCH="$(mktemp -d)"
trap 'rm -rf "${SCRATCH}"' EXIT
# A native tau on Windows does not resolve the MSYS path mktemp gives
# (/tmp/...), so a demo names the folder in the form of cygpath -m.
SCRATCH_NAME="${SCRATCH}"
if command -v cygpath >/dev/null 2>&1; then
	SCRATCH_NAME="$(cygpath -m "${SCRATCH}")"
fi

cd "$(dirname "${DEMO}")" || exit 1
# Comments are echoed by the REPL, and their words are no output of a demo, so
# they are dropped; a `# step` line stays, since it advances a run as it does
# when the demo is piped into the REPL.
awk '/^[[:space:]]*# step[[:space:]]*$/ { print; next }
	/##|^[[:space:]]*#/ { next } { print }' "$(basename "${DEMO}")" \
	| sed "s#/tmp/#${SCRATCH_NAME}/#g" \
	| "${TAU}" -X "$@"
rc=$?
[ "${rc}" -eq 0 ] || { echo "tau exited with status ${rc}" >&2; exit "${rc}"; }
echo DEMO-END
