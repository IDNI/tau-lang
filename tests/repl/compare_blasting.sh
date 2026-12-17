#!/usr/bin/env bash
# Checks predicate blasting on an open quantifier block. The formula leaves
# one variable free, so `normalize` with blasting on blasts its block instead
# of handing a closed scope to the solver. The residual must hold no
# arithmetic and no ordering, only tests of single bits, and at every value of
# the free variable it must agree with the formula itself, decided with
# blasting off. With no-quantifier, the residual must hold no quantifier
# either. With no-definitional-elimination, the blasting run turns off the
# definitional elimination of bv existentials, which would otherwise solve a
# block variable defined by an equation such as x + c = y before the blaster
# sees the block.
# Usage: compare_blasting.sh <tau-binary> <variable> <width> <formula>
#	[no-quantifier] [no-definitional-elimination]
# The exit code is the verdict. Keep it to the bash 3.2 of macOS: no
# mapfile, no associative arrays.
set -u

USAGE="usage: compare_blasting.sh <tau-binary> <variable> <width> <formula> [no-quantifier] [no-definitional-elimination]"
TAU="${1:?${USAGE}}"
VAR="${2:?${USAGE}}"
WIDTH="${3:?${USAGE}}"
FORMULA="${4:?${USAGE}}"
shift 4
NO_QUANTIFIER=0
SETTINGS=""
for check in "$@"; do
	case "${check}" in
		no-quantifier) NO_QUANTIFIER=1 ;;
		no-definitional-elimination)
			SETTINGS="set bv-definitional-elimination off. " ;;
		*) echo "${USAGE}" >&2; exit 2 ;;
	esac
done

# Resource guards, ported from the C++ helper's constants.
MEMORY_LIMIT_KB=$((16384 * 1024))
TIME_LIMIT_S=1200

# An asan build reserves terabytes of address space at start.
if [ -z "${TAU_BLASTING_NO_MEMORY_LIMIT:-}" ]; then
	ulimit -v "${MEMORY_LIMIT_KB}" 2>/dev/null || \
		echo "warning: could not apply ${MEMORY_LIMIT_KB}KB address-space limit" >&2
fi

source "${BASH_SOURCE[0]%/*}/../../scripts/resolve_timeout"

VALUES=$((1 << WIDTH))
TYPE="bv[${WIDTH}]"

# The result lines of one tau run, without their `%N: ` prefix, one per
# command that prints a result, in order. Fails on a timeout, an error or a
# nonzero exit.
run_tau() {
	local label="$1" commands="$2" out rc
	out="$(run_with_timeout "${TIME_LIMIT_S}" "${TAU}" --benchmarks false \
		--color false -e "${commands}" 2>&1)"
	rc=$?
	if [ "${rc}" -eq 124 ]; then
		echo "__TIMEOUT__ after ${TIME_LIMIT_S}s [${label}]" >&2
		return 1
	fi
	# An internal error is a failure, matching add_repl_test's Error pattern.
	if printf '%s' "${out}" | grep -q "Error" || [ "${rc}" -ne 0 ]; then
		echo "__ERROR__ tau failed with status ${rc} [${label}]" >&2
		printf '%s\n' "${out}" >&2
		return 1
	fi
	printf '%s\n' "${out}" \
		| sed 's/\x1b\[[0-9;]*m//g' \
		| grep -E '^%[0-9]+:' \
		| sed -E 's/^%[0-9]+:[[:space:]]*//'
}

# The commands that give <what> each value of the free variable in turn and
# normalize the result: two result lines per value.
evaluations() {
	local what="$1" v cmds=""
	for ((v = 0; v < VALUES; v++)); do
		cmds="${cmds} i ${what}[${VAR}:${TYPE} / { ${v} }:${TYPE}]. n %."
	done
	printf '%s' "${cmds}"
}

fail() {
	echo "FAIL: $1" >&2
	echo "  formula : ${FORMULA}" >&2
	[ -n "${RESIDUAL:-}" ] && echo "  residual: ${RESIDUAL}" >&2
	exit 1
}

ON="$(run_tau "blasting on" "${SETTINGS}set preprocessing on. set bv-blasting on. \
normalize ${FORMULA}. set preprocessing off. set bv-blasting off.\
$(evaluations %1)")" || exit 1
REF="$(run_tau "blasting off" "set preprocessing off. set bv-blasting off.\
$(evaluations "(${FORMULA})")")" || exit 1

# Blasting on: the residual, then (instantiation, verdict) per value.
RESIDUAL=""
ON_VERDICTS=()
n=0
while IFS= read -r line; do
	if [ "${n}" -eq 0 ]; then RESIDUAL="${line}"
	elif [ $((n % 2)) -eq 0 ]; then ON_VERDICTS+=("${line}"); fi
	n=$((n + 1))
done <<< "${ON}"
[ "${n}" -eq $((1 + 2 * VALUES)) ] \
	|| fail "blasting on printed ${n} results, $((1 + 2 * VALUES)) expected"

# The block reached the blaster: no arithmetic or ordering of the word-level
# formula is left (`->` and `<->` are connectives). A quantifier of the
# formula may stay, over tests of single bits, unless the case asks for none.
WORDS="${RESIDUAL//<->/ }"
WORDS="${WORDS//->/ }"
if printf '%s' "${WORDS}" | grep -qE '[-+*/%<>]|min\(|max\('; then
	fail "the residual keeps arithmetic or an ordering: blasting did not run on the block"
fi
if [ "${NO_QUANTIFIER}" -eq 1 ] \
	&& printf '%s' "${RESIDUAL}" | grep -qE '(^|[^[:alnum:]_])(ex|all)[[:space:]]'; then
	fail "the residual keeps a quantifier: the block variable was not eliminated"
fi

# Blasting off: (instantiation, verdict) per value.
REF_VERDICTS=()
n=0
while IFS= read -r line; do
	[ $((n % 2)) -eq 1 ] && REF_VERDICTS+=("${line}")
	n=$((n + 1))
done <<< "${REF}"
[ "${n}" -eq $((2 * VALUES)) ] \
	|| fail "blasting off printed ${n} results, $((2 * VALUES)) expected"

trues=0
for ((v = 0; v < VALUES; v++)); do
	on="${ON_VERDICTS[$v]}" ref="${REF_VERDICTS[$v]}"
	case "${on}${ref}" in
		TT|FF) ;;
		TF|FT) fail "at ${VAR} = ${v} the residual gives ${on}, the formula ${ref}" ;;
		*) fail "at ${VAR} = ${v} a value is not decided: residual '${on}', formula '${ref}'" ;;
	esac
	[ "${ref}" = T ] && trues=$((trues + 1))
done

# A case true or false at every value cannot tell a residual from a constant.
if [ "${trues}" -eq 0 ] || [ "${trues}" -eq "${VALUES}" ]; then
	fail "the formula is ${REF_VERDICTS[0]} at every value of ${VAR}: the case tests nothing"
fi

exit 0
