#!/usr/bin/env bash
# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
#
# Counts the lines of code that name the `wff` and `bf` wrapper nodes or step
# through them without the tree shape layer (src/tau_tree_shape.h), and fails
# when a count is above the baseline in scripts/ci/tree-shape-baseline.txt.
# A parse start (`.start = tau::bf`) is not counted.
#
#   scripts/ci/tree-shape-ratchet.sh            compare with the baseline
#   scripts/ci/tree-shape-ratchet.sh --update   write the counts as the baseline
#   scripts/ci/tree-shape-ratchet.sh --list [files...]
#                                               print the lines counted
set -euo pipefail

root="$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
baseline="$root/scripts/ci/tree-shape-baseline.txt"

names=(wrap hop kind case child trim2)
patterns=(
	'get(_typed|_raw)?\((tau::|tree<node>::|tree<node_t>::)?(wff|bf)\b'
	'\|\s*tau::(wff|bf)\b'
	'\bis\((tau::)?(wff|bf)\)|is<node(_t)?, ?tau::(wff|bf)>'
	'case\s+(tau::)?(wff|bf)\s*:'
	'(child_is\(|is_child<[^>]*,\s*)(tau|node::type)::(wff_|bf_|variable|ba_constant|constraint)'
	'\btrim2\('
)

files() {
	git -C "$root" ls-files -- src tests bindings \
		| grep -E '\.(h|cpp)$' \
		| grep -vE '^src/tau(_tree_shape(\.tmpl)?|)\.h$'
}

count() {
	local pat="$1"
	(cd "$root" && files | xargs grep -hEc "$pat" 2>/dev/null) \
		| awk '{ s += $1 } END { print s + 0 }'
}

case "${1:-}" in
--list)
	shift
	if [ $# -eq 0 ]; then mapfile -t list < <(files); else list=("$@"); fi
	for i in "${!names[@]}"; do
		(cd "$root" && grep -nHE "${patterns[$i]}" "${list[@]}" 2>/dev/null) \
			| sed "s/^/${names[$i]}: /" || true
	done
	exit 0 ;;
--update)
	: > "$baseline"
	for i in "${!names[@]}"; do
		echo "${names[$i]} $(count "${patterns[$i]}")" >> "$baseline"
	done
	cat "$baseline"
	exit 0 ;;
esac

status=0
for i in "${!names[@]}"; do
	now=$(count "${patterns[$i]}")
	was=$(awk -v n="${names[$i]}" '$1 == n { print $2 }' "$baseline" 2>/dev/null)
	was=${was:-0}
	printf '%-6s %6s (baseline %s)\n' "${names[$i]}" "$now" "$was"
	if [ "$now" -gt "$was" ]; then
		echo "  more lines than the baseline: reach the operator through the" \
			"tree shape layer (src/tau_tree_shape.h)" >&2
		status=1
	fi
done
exit $status
