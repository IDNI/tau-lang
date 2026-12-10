#!/bin/bash
# test-release-runs.sh <commit sha>
#
# Prints the Test Release runs that test <commit sha>, newest first, as a
# JSON array of objects with databaseId, headSha, displayTitle, createdAt,
# event, status and conclusion. A run tests the head of its branch, unless
# it is a manual run whose title name-run.sh ended with " on <12 hex digits>":
# that run tests the commit it names. The scheduled run ("<workflow>:
# nightly") and a run still naming itself ("<workflow>: naming the run")
# start again as another run, so they never count. The runs headed by the
# commit are listed whatever their age; a manual run that names it is found
# among the newest 100. Needs GH_TOKEN and REPO.
set -euo pipefail
shopt -s inherit_errexit

sha="${1:?usage: test-release-runs.sh <commit sha>}"
if ! [[ $sha =~ ^[0-9a-f]{40}$ ]]; then
	echo "test-release-runs: ${sha} is not a full commit sha" >&2
	exit 2
fi
fields=databaseId,headSha,displayTitle,createdAt,event,status,conclusion
{
	gh run list --repo "$REPO" --workflow test-release.yml --commit "$sha" --limit 50 --json "$fields"
	gh run list --repo "$REPO" --workflow test-release.yml --limit 100 --json "$fields"
} | jq -s --arg sha "$sha" '
	add | unique_by(.databaseId)
	| map(select(.displayTitle | test(": (naming the run|nightly)$") | not)
		| select(if .event != "push" and (.displayTitle | test(" on [0-9a-f]{12}$"))
			then ((.displayTitle[-12:]) as $named | $sha | startswith($named))
			else .headSha == $sha end))
	| sort_by(.createdAt) | reverse'
