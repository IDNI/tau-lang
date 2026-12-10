#!/usr/bin/env bash
# Usage: check_limit_timing.sh LIMIT MESSAGE_MARGIN EXIT_MARGIN COMMAND...
#
# Runs COMMAND, a tau under a time limit of LIMIT seconds, and prints its
# output, then how long after the limit its first "time limit reached"
# came and how long after that message it ended. The limit is counted from
# the start of COMMAND, so the start of tau counts in the first figure.
# The last line is "limit timing: within the margins" when the message came
# within MESSAGE_MARGIN seconds of the limit and the exit within
# EXIT_MARGIN seconds of the message, "limit timing: past a margin"
# otherwise, and "limit timing: no message" without the message.

now() {
	if [ -n "${EPOCHREALTIME:-}" ]; then echo "${EPOCHREALTIME/,/.}"
	else perl -MTime::HiRes=time -e 'printf "%.6f\n", time'; fi
}

limit=$1 message_margin=$2 exit_margin=$3
shift 3
start=$(now)
message=
while IFS= read -r line; do
	printf '%s\n' "$line"
	if [ -z "$message" ] && [[ $line == *"time limit reached"* ]]; then
		message=$(now)
	fi
done < <("$@" 2>&1)
end=$(now)
awk -v s="$start" -v m="${message:-0}" -v e="$end" -v l="$limit" \
	-v mm="$message_margin" -v em="$exit_margin" 'BEGIN {
	if (m == 0) { print "limit timing: no message"; exit }
	late = m - s - l; tail = e - m
	printf "limit timing: the message %.2f s after the limit, the exit %.2f s after the message\n", late, tail
	if (late <= mm && tail <= em) print "limit timing: within the margins"
	else print "limit timing: past a margin"
}'
