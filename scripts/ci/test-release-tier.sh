#!/bin/bash
# test-release-tier.sh
#
# Chooses what a Test Release run builds and writes tier=<tier> to
# GITHUB_OUTPUT:
#   devel  a push to devel: every platform and pack
#   full   the same, for a manual run, a run of Test Debug and the nightly run
#   skip   a scheduled run when a Test Release run has tested the head of
#          devel already
# A run of the head counts unless it was cancelled: one that finished, or one
# still queued or running, which the nightly run would only repeat. The runs
# come from test-release-runs.sh; when the lookup fails, the nightly run goes
# on. Needs GH_TOKEN, REPO and EVENT (the event name).
set -euo pipefail
shopt -s inherit_errexit

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# choose <tier> <reason>
choose() {
	echo "tier $1: $2"
	echo "tier=$1" >> "$GITHUB_OUTPUT"
	exit 0
}

case "$EVENT" in
	push)
		choose devel "a push to devel"
		;;
	schedule)
		head="$(gh api "repos/${REPO}/commits/devel" --jq .sha 2>/dev/null)" || head=""
		runs=""
		if [[ $head =~ ^[0-9a-f]{40}$ ]]; then
			runs="$("${here}/test-release-runs.sh" "$head")" || runs=""
		fi
		if [ -z "$runs" ]; then
			echo "::warning::cannot read the Test Release runs of the head of devel, so the nightly run goes on"
			choose full "the nightly run"
		fi
		tested="$(jq -r '[.[] | select(.conclusion != "cancelled")][0].databaseId // empty' <<< "$runs")"
		if [ -n "$tested" ]; then
			choose skip "Test Release run ${tested} tests the head of devel, ${head}"
		fi
		choose full "no Test Release run has tested the head of devel, ${head}"
		;;
	*)
		choose full "a manual run"
		;;
esac
