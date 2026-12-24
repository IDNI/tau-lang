#!/usr/bin/env bash
# Checks a value that `solve` prints for a function by substituting it back.
#
# Usage: check_witness.sh <tau command> <formula> <body> <functions>
#   <formula>    given to `solve`: the body, with the types of its functions
#   <body>       the formula alone, in which the functions are free
#   <functions>  "name:arity:type ...", e.g. "f:1:bv[2] g:2:bv[2]"
#
# Runs `solve <formula>`, reads the line `name := value` of each function,
# defines `name(x1, ..., xk):type := value.` (the letters x1, x2, ... of a
# printed function are its arguments, by index), and asks
# `valid <body>`: the printed functions must make the body hold. It does not
# look at the form of the values, only at whether they are solutions.
#
# Prints "witness checked" when they are, else "WITNESS CHECK FAILED: ...".
set -u

TAU_CMD="${1:?usage: check_witness.sh <tau command> <formula> <body> <functions>}"
FORMULA="${2:?formula}"
BODY="${3:?body}"
FUNS="${4:?functions}"
read -r -a TAU <<< "${TAU_CMD}"

ESC="$(printf '\033')"
strip() { sed -e "s/${ESC}\[[0-9;]*m//g" -e 's/\r$//'; }

OUT="$("${TAU[@]}" -e "solve ${FORMULA}" 2>&1 < /dev/null | strip)"
printf 'solve %s\n%s\n' "${FORMULA}" "${OUT}"

DEFS=""
for spec in ${FUNS}; do
	name="${spec%%:*}"
	rest="${spec#*:}"
	arity="${rest%%:*}"
	type="${rest#*:}"
	value="$(printf '%s\n' "${OUT}" | sed -n "s/^[[:space:]]*${name}\((x[0-9, x]*)\)\{0,1\}[[:space:]]*:=[[:space:]]*//p" | head -n 1)"
	value="${value%"${value##*[![:space:]]}"}"
	value="${value%.}"
	value="${value%,}"
	if [[ -z "${value}" ]]; then
		echo "WITNESS CHECK FAILED: no value printed for ${name}"
		exit 0
	fi
	params=""
	for ((i = 1; i <= arity; i++)); do
		params+="${params:+, }x${i}"
	done
	DEFS+="${name}(${params}):${type} := ${value}. "
done

CHECK="${DEFS}valid ${BODY}"
OUT2="$("${TAU[@]}" -e "${CHECK}" 2>&1 < /dev/null | strip)"
printf '%s\n%s\n' "${CHECK}" "${OUT2}"
if printf '%s\n' "${OUT2}" | grep -Eq ': T$'; then
	echo "witness checked"
else
	echo "WITNESS CHECK FAILED: the printed functions do not satisfy the formula"
fi
