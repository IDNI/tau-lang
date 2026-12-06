#!/bin/bash
# prune-nightlies.sh <days>
#
# Deletes the nightly releases that are still drafts and are older than
# <days> days, with their tag when one exists. A nightly is the release named
# nightly-<YYYY-MM-DD> by Nightly Packages, and its age comes from that date:
# the API's created_at of a release can be the date of its commit. A
# published release, and a release of any other name, stays. A release is
# deleted by its id once its draft state has been read again, since a
# published release can carry the same tag name. Needs GH_TOKEN and REPO,
# with contents: write.
set -euo pipefail
shopt -s inherit_errexit

days="${1:?usage: prune-nightlies.sh <days>}"
cutoff="$(date -u -d "${days} days ago" +%F)"
releases="$(gh api --paginate "repos/${REPO}/releases?per_page=100" | jq -s 'add // []')"
published="$(jq -r '.[] | select(.draft | not) | .tag_name' <<< "$releases")"
old="$(jq -r --arg cutoff "$cutoff" '.[]
	| select(.draft and (.tag_name | test("^nightly-[0-9]{4}-[0-9]{2}-[0-9]{2}$"))
		and .tag_name[8:] < $cutoff)
	| "\(.id) \(.tag_name)"' <<< "$releases")"
echo "nightly drafts before ${cutoff}: $(grep -c . <<< "$old" || true)"
while read -r id tag; do
	[ -n "$id" ] || continue
	if [ "$(gh api "repos/${REPO}/releases/${id}" --jq .draft)" != true ]; then
		echo "${tag}: published since, kept"
		continue
	fi
	gh api -X DELETE "repos/${REPO}/releases/${id}" > /dev/null
	echo "deleted the draft ${tag}"
	if gh api "repos/${REPO}/git/ref/tags/${tag}" --silent 2> /dev/null \
			&& ! grep -qxF "$tag" <<< "$published"; then
		gh api -X DELETE "repos/${REPO}/git/refs/tags/${tag}" > /dev/null
		echo "deleted the tag ${tag}"
	fi
done <<< "$old"
