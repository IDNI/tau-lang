#!/usr/bin/env bash
# Reads the output of a run on stdin, passes it through, and checks with tau
# itself, step by step, what the run's specification asks of the values it
# printed. Each printed value is read back as the constant { v }:<type>, so
# the check holds for any value of an atomless algebra, not only 0 and 1. A
# value of type tau that a run computed can print as an expression over
# constants, `({ A }:tau & { B }:tau')`, which is read as it stands.
#
# <property> is one of
#   decreasing   o1[t] != 0 at every step, and o1[t] < o1[t-1] from step 1 on
#   below_input  as decreasing; also o1[0] < i1[0] when i1[0] != 0, and from
#                step 1 on o1[t] < o1[t-1] & i1[t] when that is not 0
#   meet         o1[0] = 1; from step 1 on, when o1[t-1] & i1[t] != 0,
#                o1[t] = o1[t-1] & i1[t] and 0 < o2[t] < o1[t]
#
# It prints "ATOMLESS CHECK FAILED at step <k>: <formula>" for each step that
# fails, and "atomless run checked at <n> steps" when every step of at least
# <min steps> steps holds.
# Usage: check_atomless_run.sh <tau command> <type> <property> <min steps>
set -u

TAU_CMD="${1:?usage: check_atomless_run.sh <tau command> <type> <property> <min steps>}"
TYPE="${2:?type}"
PROP="${3:?property}"
MIN="${4:?min steps}"
read -r -a TAU <<< "${TAU_CMD}"

ESC="$(printf '\033')"
OUT="$(sed -e "s/${ESC}\[[0-9;]*m//g" -e 's/\r$//')"
printf '%s\n' "${OUT}"

declare -A VAL
LAST=-1
while IFS= read -r line; do
	if [[ ${line} =~ ^(o1|o2)\[([0-9]+)\]\ *:=\ *(.*)$ ]]; then
		VAL[${BASH_REMATCH[1]},${BASH_REMATCH[2]}]="${BASH_REMATCH[3]}"
		if (( BASH_REMATCH[2] > LAST )); then LAST=${BASH_REMATCH[2]}; fi
	elif [[ ${line} =~ ^i1\[([0-9]+)\]\ *:\ *[^:=]*:=\ *(.*)$ ]]; then
		v="${BASH_REMATCH[2]}"
		# a tau value given at a prompt ends with the period of its command
		if [[ ${TYPE} == tau ]]; then v="${v%.}"; fi
		VAL[i1,${BASH_REMATCH[1]}]="${v}"
	fi
done <<< "${OUT}"

# Whether a printed value of type tau is a term over constants
# (`{ A }:tau'`, `({ A }:tau & { B }:tau)`): nothing but operators and
# parentheses is left without its constants, innermost first. Braces around a
# term are a syntax error, and it is read as it is printed.
is_term() {
	local v="$1" w
	[[ ${v} == *"}:tau"* ]] || return 1
	while w="$(sed -E 's/\{[^{}]*\}:[a-z]+(\[[0-9]+\])?//' <<< "${v}")" \
		&& [[ ${w} != "${v}" ]]; do v="${w}"; done
	[[ ${v} =~ ^[]\[()\&|^\'\ ]*$ ]]
}

# the constant of a printed value; empty when the value was not printed
c() {
	local v="${VAL[$1,$2]-}"
	[[ -n ${v} ]] || return
	if [[ ${TYPE} == tau ]] && is_term "${v}"; then printf '(%s)' "${v}"
	else printf '{ %s }:%s' "${v}" "${TYPE}"; fi
}

FAILED=0
check() { # <step> <formula>
	local res
	res="$("${TAU[@]}" --benchmarks false -e "normalize $2" 2>&1)"
	if ! grep -q '^%1: T' <<< "${res}"; then
		echo "ATOMLESS CHECK FAILED at step $1: $2"
		echo "${res}" | head -3
		FAILED=1
	fi
}

for (( k = 0; k <= LAST; ++k )); do
	o="$(c o1 ${k})"
	if [[ -z ${o} ]]; then
		echo "ATOMLESS CHECK FAILED at step ${k}: o1[${k}] was not printed"
		FAILED=1; continue
	fi
	p=""; (( k > 0 )) && p="$(c o1 $((k - 1)))"
	i="$(c i1 ${k})"
	case "${PROP}" in
	decreasing|below_input)
		f="${o} != 0"
		(( k > 0 )) && f+=" && ${o} < ${p}"
		if [[ ${PROP} == below_input && -n ${i} ]]; then
			if (( k == 0 )); then
				f+=" && (${i} = 0 || ${o} < ${i})"
			else
				f+=" && ((${p} & ${i}) = 0 || ${o} < (${p} & ${i}))"
			fi
		fi ;;
	meet)
		if (( k == 0 )); then
			f="${o} = 1"
		else
			o2="$(c o2 ${k})"
			if [[ -z ${i} ]]; then
				# the run reads no input when none can matter: o1[t-1] = 0
				f="${p} = 0"
			elif [[ -z ${o2} ]]; then
				echo "ATOMLESS CHECK FAILED at step ${k}: o2 was not printed"
				FAILED=1; continue
			else
				f="(${p} & ${i}) = 0 || (${o} = (${p} & ${i}) && 0 < ${o2} && ${o2} < ${o})"
			fi
		fi ;;
	*)
		echo "ATOMLESS CHECK FAILED: unknown property ${PROP}"; exit 0 ;;
	esac
	check "${k}" "${f}"
done

STEPS=$(( LAST + 1 ))
if (( STEPS < MIN )); then
	echo "ATOMLESS CHECK FAILED: ${STEPS} steps printed, ${MIN} expected"
elif (( FAILED == 0 )); then
	echo "atomless run checked at ${STEPS} steps"
fi
