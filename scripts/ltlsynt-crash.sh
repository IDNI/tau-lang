#!/bin/bash
# ltlsynt-crash.sh <ltlsynt> <folder>: runs the ltlsynt calls that die by
# SIGSEGV on an Intel Mac, under several settings, and prints how often each
# died and the stack trace of the crashes.
set -u
export LTLSYNT="$1" OUT="$2" RUNS="${RUNS:-300}"
mkdir -p "$OUT/runs" "$OUT/reports"
cd "$OUT" || exit 1

cat > overflow.ltl <<'LTL'
(((1 U G(p0))) | (((!G((1 U !p0))) | (((!(1 U p1)) | (G(p2))) & ((!G(p2)) | ((1 U p1))))) & ((!((!(1 U p1) | G(p2)) & (!G(p2) | (1 U p1)))) | (G((1 U !p0))))))
LTL
echo 'G(p0 -> F p1) & G(!p1 | X p2)' > other.ltl

echo "== machine"
sw_vers 2>/dev/null
sysctl -n machdep.cpu.brand_string machdep.cpu.features machdep.cpu.leaf7_features hw.ncpu hw.memsize 2>/dev/null
echo "soft limits"; ulimit -a
echo "hard limit of the stack: $(ulimit -Hs)"
env | grep -iE '^(malloc|dyld|spot)' || echo "no Malloc, DYLD or SPOT variable"

# one.sh <setting> <number> <formula file> <arguments...>: one run, with its
# output through a pipe as tau reads it; prints the exit status.
cat > one.sh <<'SH'
#!/bin/bash
s=$1 n=$2 f=$3; shift 3
"$LTLSYNT" -F "$f" --outs=p0,p1,p2 "$@" 2> "runs/$s.$n.err" | cat > "runs/$s.$n.out"
r=${PIPESTATUS[0]}
echo "exit $r output $(cksum < "runs/$s.$n.out" | cut -d' ' -f1)"
[ "$r" -lt 128 ] && rm -f "runs/$s.$n.err" "runs/$s.$n.out"
exit 0
SH
GAME=(--polarity=no --decompose=no --global-equivalence=no --bypass=no --print-game-hoa)

# measure <setting> <runs> <formula file> <arguments...>
measure() {
	local s=$1 n=$2; shift 2
	local t0=$SECONDS
	seq "$n" | xargs -P 4 -I{} bash one.sh "$s" {} "$@" > "$s.txt"
	echo "$s, $n runs, $((SECONDS - t0)) s: $(sort "$s.txt" | uniq -c | sort -rn | head -6 | tr -s ' ' | tr '\n' ';')"
}

echo "== how often each call dies"
measure game           "$RUNS" overflow.ltl "${GAME[@]}" --algo=acd
measure verdict        "$RUNS" overflow.ltl --algo=acd
measure default        "$RUNS" overflow.ltl
measure game-ps        "$RUNS" overflow.ltl "${GAME[@]}" --algo=ps
measure other-formula  "$RUNS" other.ltl "${GAME[@]}" --algo=acd
( ulimit -s "$(ulimit -Hs)" && measure game-hard-stack "$RUNS" overflow.ltl "${GAME[@]}" --algo=acd )

echo "== the game call with other settings of the allocator"
( export MallocNanoZone=0; measure game-no-nano "$RUNS" overflow.ltl "${GAME[@]}" --algo=acd )
( export MallocScribble=1 MallocPreScribble=1; measure game-scribble "$RUNS" overflow.ltl "${GAME[@]}" --algo=acd )
( export MallocGuardEdges=1 MallocCheckHeapStart=1000 MallocCheckHeapEach=1000; measure game-heap-check 40 overflow.ltl "${GAME[@]}" --algo=acd )
if [ -f /usr/lib/libgmalloc.dylib ]; then
	( export DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib; measure game-guard-malloc 12 overflow.ltl "${GAME[@]}" --algo=acd )
fi
if command -v codesign > /dev/null; then
	cp "$LTLSYNT" signed-ltlsynt && codesign -s - -f signed-ltlsynt && \
		LTLSYNT="$PWD/signed-ltlsynt" measure game-signed "$RUNS" overflow.ltl "${GAME[@]}" --algo=acd
fi

echo "== in the debugger, until it dies"
if command -v lldb > /dev/null; then
	sudo DevToolsSecurity -enable > /dev/null 2>&1
	for i in $(seq 40); do
		perl -e 'alarm 60; exec @ARGV' lldb --batch \
			-o 'settings set target.disable-aslr false' -o run \
			-k 'thread info' -k 'bt all' -k 'register read' \
			-k 'disassemble --start-address "$pc-48" --count 24' \
			-k 'memory region $pc' -k 'memory region $sp' \
			-k 'memory read --size 8 --format x --count 48 $sp' \
			-k 'image list' -k quit \
			-- "$LTLSYNT" -F overflow.ltl --outs=p0,p1,p2 "${GAME[@]}" --algo=acd > "lldb.$i" 2>&1 < /dev/null
		if grep -q 'stop reason = ' "lldb.$i"; then
			echo "died in run $i"; grep -vE '^State=|^\{ ' "lldb.$i" | cut -c1-240 | head -160; break
		fi
	done
	[ "$i" = 40 ] && { echo "no crash in 40 runs; the last one:"; tail -5 "lldb.40"; }
fi

echo "== crash reports of the system"
[ "$(uname)" = Darwin ] && sleep 15 # the system writes a report some seconds after the crash
cp ~/Library/Logs/DiagnosticReports/*ltlsynt* reports/ 2>/dev/null
ls reports | head -40
python3 - reports <<'PY'
import collections, glob, json, sys
seen = collections.Counter()
for f in sorted(glob.glob(sys.argv[1] + '/*.ips')):
    head, _, body = open(f, errors='replace').read().partition('\n')
    try: r = json.loads(body)
    except ValueError: print('not read:', f); continue
    images = r.get('usedImages', [])
    t = r['threads'][r.get('faultingThread', 0)]
    def frame(x):
        i = images[x['imageIndex']] if x.get('imageIndex', -1) < len(images) else {}
        return f"{i.get('name', '?')} {x.get('symbol', hex(x.get('imageOffset', 0)))} + {x.get('symbolLocation', 0)}"
    key = ' < '.join(frame(x)[:90] for x in t['frames'][:6]); seen[key] += 1
    if seen[key] > 2: continue
    print('---', f); print('exception', r.get('exception')); print('termination', r.get('termination')); print('region', r.get('vmRegionInfo', '')[:900])
    for x in t['frames'][:40]: print('   ', frame(x)[:220])
    print('registers', json.dumps(t.get('threadState', {}))[:2600])
print('different stacks:'); [print(f'{n:5d}  {k}') for k, n in seen.most_common()]
PY
