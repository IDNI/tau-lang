#!/bin/bash
# publish-guard.sh
#
# Decides whether a Test Release run publishes the store packages it builds,
# and writes allowed=true or allowed=false to GITHUB_OUTPUT. Only a push or a
# manual run on devel, main or devel-tklip by a writer publishes. A named
# commit builds its own recipes, so it publishes only when one of them holds
# it. Needs GH_TOKEN, REPO, EVENT (the event name), REF (the
# full ref) and ACTOR; NIGHTLY is true for the nightly run, and COMMIT is the
# commit a manual run names.
set -euo pipefail
shopt -s inherit_errexit

# decide <true|false> <reason>
decide() {
	echo "$2"
	echo "allowed=$1" >> "$GITHUB_OUTPUT"
	exit 0
}

if [ "${NIGHTLY:-}" = true ]; then
	decide false "nightly run: publishing is off, only a push or a manual run publishes"
fi
case "$EVENT" in
	push|workflow_dispatch) ;;
	*) decide false "${EVENT} run: publishing is off, only a push or a manual run publishes" ;;
esac
case "$REF" in
	refs/heads/devel|refs/heads/main|refs/heads/devel-tklip) ;;
	*) decide false "ref ${REF}: publishing is off, only devel, main and devel-tklip publish" ;;
esac

if [ -n "${COMMIT:-}" ]; then
	sha="$(gh api "repos/${REPO}/commits/${COMMIT}" --jq .sha 2>/dev/null)" || sha=""
	if ! [[ $sha =~ ^[0-9a-f]{40}$ ]]; then
		decide false "commit ${COMMIT}: it does not resolve, so publishing is off"
	fi
	# compare/<base>...<head> is ahead or identical when the base is an
	# ancestor of the head or the head itself.
	holder=""
	for branch in devel main devel-tklip; do
		status="$(gh api "repos/${REPO}/compare/${sha}...${branch}?per_page=1" --jq .status 2>/dev/null)" \
			|| status=""
		case "$status" in
			ahead|identical) holder="$branch"; break ;;
		esac
	done
	if [ -z "$holder" ]; then
		decide false "commit ${sha}: neither devel nor main holds it, nor does devel-tklip, so publishing is off"
	fi
	echo "commit ${sha}: ${holder} holds it"
fi

perm="$(gh api "repos/${REPO}/collaborators/${ACTOR}/permission" --jq '.permission')" \
	|| { echo "::warning::cannot read the permission of ${ACTOR}"; perm=""; }
echo "pusher ${ACTOR}: permission '${perm}'"
case "$perm" in
	write|maintain|admin) decide true "publishing is on" ;;
	*) decide false "publishing is off: ${ACTOR} cannot write" ;;
esac
