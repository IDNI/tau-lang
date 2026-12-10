#!/bin/bash
# wait-test-release-artifact.sh <commit> <artifact> <minutes>
#
# Waits for the Test Release run of <commit> (the newest run that
# test-release-runs.sh finds) to upload <artifact> and writes run_id=<id> to
# GITHUB_OUTPUT, for actions/download-artifact. When the run ends without the
# artifact, it says so in the step summary, writes no run_id and succeeds;
# after <minutes> without a run that has it, it fails. Needs GH_TOKEN and
# REPO.
set -euo pipefail
shopt -s inherit_errexit

want="${1:?usage: wait-test-release-artifact.sh <commit> <artifact> <minutes>}"
artifact="${2:?usage: wait-test-release-artifact.sh <commit> <artifact> <minutes>}"
minutes="${3:?usage: wait-test-release-artifact.sh <commit> <artifact> <minutes>}"
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

sha="$(gh api "repos/${REPO}/commits/${want}" --jq .sha)"
echo "waiting for ${artifact} of the Test Release run of ${sha}"
limit=$(( $(date +%s) + minutes * 60 ))
run_id=""
while :; do
	if [ -z "$run_id" ]; then
		run_id="$("${here}/test-release-runs.sh" "$sha" | jq -r '.[0].databaseId // empty')"
		[ -z "$run_id" ] || echo "Test Release run ${run_id} of ${sha}"
	fi
	if [ -n "$run_id" ]; then
		found="$(gh api "repos/${REPO}/actions/runs/${run_id}/artifacts?name=${artifact}" \
			--jq "[.artifacts[] | select(.name == \"${artifact}\" and (.expired | not))] | length")"
		if [ "$found" -gt 0 ]; then
			echo "run_id=${run_id}" >> "$GITHUB_OUTPUT"
			exit 0
		fi
		status="$(gh api "repos/${REPO}/actions/runs/${run_id}" --jq .status)"
		if [ "$status" = completed ]; then
			message="Test Release run ${run_id} of ${sha} ended without the ${artifact} artifact."
			echo "::notice::${message}"
			[ -z "${GITHUB_STEP_SUMMARY:-}" ] || echo "$message" >> "$GITHUB_STEP_SUMMARY"
			exit 0
		fi
	fi
	if [ "$(date +%s)" -ge "$limit" ]; then
		echo "::error::no ${artifact} artifact of a Test Release run of ${sha} after ${minutes} minutes"
		exit 1
	fi
	sleep 60
done
