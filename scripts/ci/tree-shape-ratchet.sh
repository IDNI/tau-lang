#!/usr/bin/env bash
# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
#
# Fails when code builds, tests or steps into a `wff` or `bf` node: no formula
# tree holds one, `wff` and `bf` are grammar symbols only. A parse start
# (`.start = tau::bf`) and a kind handed around as a number are no such use.
# tests/unit/test_tree_shape.cpp is left out: it checks that no tree holds one.
#
#   scripts/ci/tree-shape-ratchet.sh                   check
#   scripts/ci/tree-shape-ratchet.sh --list [files...] print the lines found
set -euo pipefail

root="$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"

names=(build step test)
patterns=(
	'\bget(_typed|_raw)?\((tau|tree<node>|tree<node_t>|node::type)::(wff|bf)\b'
	'\|\|?\s*tau::(wff|bf)\b'
	'\bis\((tau::|node::type::)(wff|bf)\)|is<node(_t)?, ?tau::(wff|bf)>'
)

files() {
	git -C "$root" ls-files -- src tests bindings \
		| grep -E '\.(h|cpp)$' \
		| grep -vE '^tests/unit/test_tree_shape\.cpp$'
}

list() {
	for i in "${!names[@]}"; do
		(cd "$root" && grep -nHE "${patterns[$i]}" "$@" 2>/dev/null) \
			| sed "s/^/${names[$i]}: /" || true
	done
}

if [ "${1:-}" = "--list" ]; then
	shift
	if [ $# -eq 0 ]; then mapfile -t f < <(files); else f=("$@"); fi
	list "${f[@]}"
	exit 0
fi

mapfile -t f < <(files)
found="$(list "${f[@]}")"
if [ -n "$found" ]; then
	echo "$found"
	echo "code names a wff or bf node; no tree holds one" \
		"(see src/tau_tree_shape.h)" >&2
	exit 1
fi
exit 0
