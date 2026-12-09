#!/usr/bin/env bash
# Times the GR(1) engine (--gr1-route native, with and without the
# self-check, which plays its strategy), the default route (auto) and the
# ltlsynt route (--gr1-route off, with and without the self-check), one
# fresh process per run.
# Usage: bench_gr1.sh <tau binary> <out dir> [reps=3] [max arbiter clients=9]
set -u
T=$1; OUT=$2; REPS=${3:-3}; KMAX=${4:-9}
mkdir -p "$OUT"
declare -a NAMES SPECS
add() { NAMES+=("$1"); SPECS+=("$2"); }

# the k-client arbiter of tests/repl/gr1_specs.cmake
arbiter() {
	local k=$1 mx="" a b j spec
	for ((a = 1; a <= k; ++a)); do
		for ((b = a + 1; b <= k; ++b)); do
			[ -n "$mx" ] && mx+=" && "
			mx+="!(o$a[t]:bv[1] = 1 && o$b[t]:bv[1] = 1)"
		done
	done
	spec="G ($mx)"
	for ((j = 1; j <= k; ++j)); do
		spec+=" && G (i$j[t]:bv[1] = 1 -> F o$j[t]:bv[1] = 1)"
	done
	echo "$spec"
}
for ((k = 2; k <= KMAX; ++k)); do add "arbiter$k" "$(arbiter $k)"; done
add A_unreal_input "G (o1[t]:bv[1] = i1[t]:bv[1]) && F (o1[t]:bv[1] = 1)"
add B_real_trivial "G (i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1) && F (o1[t]:bv[1] = 1)"
add C_counter_pinned "o1[0]:bv[4] = {0}:bv[4] && G (o1[t]:bv[4] = o1[t-1]:bv[4] + {1}:bv[4]) && F (o1[t]:bv[4] = {15}:bv[4])"
add D_qlt_unreal "G (o1[t]:qlt >= i1[t]:qlt) && F (o1[t]:qlt = {5}:qlt)"
add E_bv8_reset "G ((i1[t]:bv[1] = 1 -> o1[t]:bv[8] = {0}:bv[8]) && (i1[t]:bv[1] = 0 -> o1[t]:bv[8] = o1[t-1]:bv[8] + {1}:bv[8])) && F (o1[t]:bv[8] = {9}:bv[8] && o1[t-1]:bv[8] = {8}:bv[8])"
add S24_assumed "((G (F i1[t]:bv[1] = 1))) -> ((G (o1[t]:bv[1] = 1 -> i1[t-1]:bv[1] = 1)) && (G (F o1[t]:bv[1] = 1)))"
add S24_unassumed "(G (o1[t]:bv[1] = 1 -> i1[t-1]:bv[1] = 1)) && (G (F (o1[t]:bv[1] = 1)))"

CONFIGS=(native native_nocheck auto off off_nocheck)
run_one() { # name config spec rep
	local name=$1 cfg=$2 spec=$3 rep=$4 route env=()
	case $cfg in
		native) route=native ;;
		native_nocheck) route=native; env=(TAU_LTL_SELF_CHECK_STEPS=0) ;;
		auto) route=auto ;;
		off) route=off ;;
		off_nocheck) route=off; env=(TAU_LTL_SELF_CHECK_STEPS=0) ;;
	esac
	local log="$OUT/$name.$cfg.$rep.log" t0 t1
	t0=$(date +%s%N)
	( ulimit -v 16000000; env "${env[@]}" timeout 300 "$T" --benchmarks false \
		--gr1-route "$route" -e "realizable $spec" > "$log" 2>&1 )
	t1=$(date +%s%N)
	local verdict
	verdict=$(grep -oE '\[(gr1|ltl_aba)\] [A-Z]+|%[0-9]+: [TF]|UNKNOWN' "$log" \
		| tr '\n' ' ' | sed 's/ $//')
	printf '%s\t%s\t%s\t%s\t%s\n' "$name" "$cfg" "$rep" \
		$(( (t1 - t0) / 1000000 )) "${verdict:-none}" >> "$OUT/runs.tsv"
}

: > "$OUT/runs.tsv"
for ((rep = 1; rep <= REPS; ++rep)); do
	for i in "${!NAMES[@]}"; do
		for cfg in "${CONFIGS[@]}"; do
			run_one "${NAMES[$i]}" "$cfg" "${SPECS[$i]}" "$rep"
		done
	done
done

# the median per spec and configuration
sort -t$'\t' -k1,1 -k2,2 -k4,4n "$OUT/runs.tsv" | awk -F'\t' '
	{ key = $1 "\t" $2; v[key, ++n[key]] = $4; verdict[key] = $5
	  if (!(key in seen)) { seen[key] = 1; order[++m] = key } }
	END { for (i = 1; i <= m; ++i) { k = order[i]
		printf "%s\t%s\t%s\n", k, v[k, int((n[k] + 1) / 2)], verdict[k] } }' \
	> "$OUT/medians.tsv"
cat "$OUT/medians.tsv"
