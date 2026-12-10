#!/bin/bash
# benchmark-report.sh <records dir> <data worktree>
#
# Compares each benchmark record, <records dir>/<series>.json, with the records
# of its series on the benchmarks-data branch, stores it there and pushes the
# branch. Reports of other runs push to the same branch: when one pushed
# first, the report starts again from the new tip and compares again over it,
# up to five times. A comparison exits 0, or 2 at failure level; any other
# status is a crash, and that record is not stored. A failed store stores
# nothing.
#
# Run from a clone whose origin holds benchmarks-data (the first report
# creates the branch); <data worktree> is the folder the branch is checked out
# in. Writes level (0, or 2 at failure level), comment (yes when ./comment.md
# holds a commit comment) and crashed (the series whose comparison crashed)
# to GITHUB_OUTPUT, and the summaries to GITHUB_STEP_SUMMARY. Reads
# DASHBOARD_URL, and BRANCH, SHA and GITHUB_RUN_ID for the commit message.
set -euo pipefail
shopt -s inherit_errexit nullglob

records="${1:?usage: benchmark-report.sh <records dir> <data worktree>}"
data="${2:?usage: benchmark-report.sh <records dir> <data worktree>}"
ci="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
sha="${SHA:-}"
tip=refs/remotes/origin/benchmarks-data
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

# Checks out the newest benchmarks-data in a new <data worktree>, or starts
# the orphan branch when origin has none.
checkout_data() {
	local rc=0
	if [ -d "$data" ]; then
		git worktree remove --force "$data"
	fi
	if git rev-parse -q --verify refs/heads/benchmarks-data > /dev/null; then
		git branch -q -D benchmarks-data
	fi
	git ls-remote --exit-code --heads origin benchmarks-data > /dev/null || rc=$?
	case "$rc" in
		0)
			git fetch -q --depth 1 origin "+refs/heads/benchmarks-data:${tip}"
			git worktree add -q -b benchmarks-data "$data" "$tip"
			;;
		2)
			git worktree add -q --orphan -b benchmarks-data "$data"
			printf '%s\n' '# tau-lang benchmarks data' '' \
				'Records of the Benchmarks workflow (.github/workflows/benchmarks.yml):' \
				'one file per run under data/<series>/, with index.json and history.json' \
				'per series, written by scripts/ci/benchmark-store.py and read by the' \
				'dashboard at docs/benchmarks/. Do not edit by hand.' > "$data/README.md"
			mkdir -p "$data/data"
			;;
		*)
			echo "::error::cannot read the branches of origin"
			exit 1
			;;
	esac
	git -C "$data" config user.name "github-actions[bot]"
	git -C "$data" config user.email "41898282+github-actions[bot]@users.noreply.github.com"
}

# crashed_series <series>: whether the comparison of <series> crashed.
crashed_series() {
	local s
	for s in "${crashed[@]}"; do
		[ "$s" != "$1" ] || return 0
	done
	return 1
}

attempt=1
while :; do
	checkout_data
	rm -rf "$work"
	work="$(mktemp -d)"
	level=0
	crashed=()
	for record in "$records"/*.json; do
		series="$(basename "$record" .json)"
		rc=0
		python3 -I "$ci/benchmark-compare.py" \
			--current "$record" --data "$data/data/${series}" \
			--summary "$work/summary-${series}.md" --comment "$work/comment-${series}.md" \
			--flags "$work/flags-${series}.json" --annotations \
			--dashboard-url "${DASHBOARD_URL:-}#series=${series}" \
			> "$work/out-${series}.txt" || rc=$?
		case "$rc" in
			0) ;;
			2) level=2 ;;
			*)
				echo "::error::benchmark-compare.py exited ${rc} on the ${series} record, which is not stored"
				crashed+=("$series")
				continue
				;;
		esac
		if ! python3 -I "$ci/benchmark-store.py" \
			--data "$data/data" --record "$record" --flags "$work/flags-${series}.json"; then
			echo "::error::benchmark-store.py failed on the ${series} record, so no record is stored"
			exit 1
		fi
	done
	git -C "$data" add -A
	if git -C "$data" diff --cached --quiet; then
		echo "nothing to store"
		break
	fi
	git -C "$data" commit -q -m "Record ${BRANCH:-} ${sha::8} (run ${GITHUB_RUN_ID:-})"
	if git -C "$data" push -q origin HEAD:benchmarks-data; then
		break
	fi
	if [ "$attempt" -ge 5 ]; then
		echo "::error::benchmarks-data still moves after ${attempt} attempts, so no record is stored"
		exit 1
	fi
	echo "another report pushed to benchmarks-data first; comparing again over its new tip"
	sleep $(( attempt * 10 ))
	attempt=$(( attempt + 1 ))
done

# The outputs of the comparisons whose records are stored.
: > comment.md
for record in "$records"/*.json; do
	series="$(basename "$record" .json)"
	[ ! -f "$work/out-${series}.txt" ] || cat "$work/out-${series}.txt"
	if ! crashed_series "$series"; then
		[ ! -f "$work/summary-${series}.md" ] || cat "$work/summary-${series}.md" >> "${GITHUB_STEP_SUMMARY:-/dev/null}"
		[ ! -s "$work/comment-${series}.md" ] || cat "$work/comment-${series}.md" >> comment.md
	fi
done
{
	echo "level=${level}"
	echo "comment=$([ -s comment.md ] && echo yes || echo no)"
	echo "crashed=${crashed[*]}"
} >> "$GITHUB_OUTPUT"
