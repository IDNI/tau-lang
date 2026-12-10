#!/bin/bash
# test-release-tier.sh
#
# Chooses what a Test Release run builds and writes tier=<tier> to
# GITHUB_OUTPUT:
#   devel   a push to devel: every platform and pack
#   full    the same, for a manual run on devel or main, a manual run whose
#           tier input is full, a run of Test Debug and the nightly run
#   branch  a manual run on any other branch, or one whose tier input is
#           branch: Linux x86_64 with the default pack, macOS arm64 and
#           Windows x86_64
#   skip    a scheduled run when a Test Release run has tested the head of
#           devel already
# A run of the head counts once it has finished, unless it was cancelled; one
# still queued or running does not, so the nightly run tests that head. The runs
# come from test-release-runs.sh; when the lookup fails, the nightly run goes
# on. Needs GH_TOKEN, REPO, EVENT (the event name) and REF (the full ref);
# TIER is the tier input of a manual run (auto, branch or full), NIGHTLY is
# true for the nightly run, and BUILD_TYPE is set when Test Debug calls the
# workflow.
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
		tested="$(jq -r '[.[] | select(.status == "completed" and .conclusion != "cancelled")][0].databaseId // empty' <<< "$runs")"
		if [ -n "$tested" ]; then
			choose skip "Test Release run ${tested} tests the head of devel, ${head}"
		fi
		choose full "no Test Release run has tested the head of devel, ${head}"
		;;
esac
if [ -n "${BUILD_TYPE:-}" ]; then
	choose full "Test Debug runs every job"
fi
if [ "${NIGHTLY:-}" = true ]; then
	choose full "the nightly run"
fi
case "${TIER:-auto}" in
	full|branch) choose "$TIER" "the tier input of the run" ;;
esac
ref="${REF:-}"
case "$ref" in
	refs/heads/devel|refs/heads/main) choose full "a manual run on ${ref#refs/heads/}" ;;
	*) choose branch "a manual run on ${ref#refs/heads/}" ;;
esac
