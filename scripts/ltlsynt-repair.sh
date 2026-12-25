#!/bin/bash
# ltlsynt-repair.sh <published package> <repaired package>: runs the tools of
# both on input they give up on by an exception, and checks how they end, the
# unwind entries of all tools and the package. Fails unless the second is right.
set -u
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
published="$1" repaired="$2" runs="${RUNS:-300}" bad=0
work="$(mktemp -d)" && cd "$work" || exit 1

cat > overflow.ltl <<'LTL'
(((1 U G(p0))) | (((!G((1 U !p0))) | (((!(1 U p1)) | (G(p2))) & ((!G(p2)) | ((1 U p1))))) & ((!((!(1 U p1) | G(p2)) & (!G(p2) | (1 U p1)))) | (G((1 U !p0))))))
LTL
python3 -c '
n = range(20)
print("HOA: v1\nStates: 1\nStart: 0\nAP: 1 \"a\"\nAcceptance: 20", "&".join(f"Inf({i})" for i in n))
print("--BODY--\nState: 0\n[t] 0 {%s}\n--END--" % " ".join(map(str, n)))' > twenty.hoa

cat > one.sh <<'SH'
#!/bin/bash
n=$1; shift
{ "$@" > /dev/null 2> "err.$n"; } 2> /dev/null # and no word of the shell on a signal
r=$?
grep -q 'Too many acceptance sets used' "err.$n" && echo "exit $r with the message" || echo "exit $r without the message"
SH
# ask <right|any> <tool> <arguments...>
ask() {
	local want=$1 tool=$2; shift 2
	seq "$runs" | xargs -P 4 -I{} bash one.sh {} "$tool" "$@" > ended.txt
	echo "  $(basename "$tool"): $(sort ended.txt | uniq -c | tr -s ' ' | tr '\n' ';')"
	[ "$want" = any ] || [ "$(sort -u ended.txt)" = "exit 2 with the message" ] || bad=1
}
for p in "$published" "$repaired"; do
	[ "$p" = "$repaired" ] && { want=right; echo "== repaired"; } || { want=any; echo "== published"; }
	ask $want "$p/bin/ltlsynt" -F overflow.ltl --outs=p0,p1,p2
	ask $want "$p/bin/autfilt" twenty.hoa --product=twenty.hoa
	if [ "$(uname)" = Darwin ]; then
		python3 "$root/scripts/unwind-entries.py" "$p"/bin/* || [ $want = any ] || bad=1
	fi
	cmake -DPREFIX="$p" -DPATCH_DIR="$root/scripts/dep/common/spot/patches" -DEXE_SUFFIX= \
		-P "$root/tests/packaging/check_spot_package.cmake" > check.txt 2>&1
	r=$?; echo "  package check: status $r"; grep -v '^$' check.txt | head -4
	[ $r = 0 ] || [ $want = any ] || bad=1
done
echo "== speed, 100 verdicts each"
for p in "$published" "$repaired" "$published" "$repaired"; do
	( time for i in $(seq 100); do "$p/bin/ltlsynt" -F overflow.ltl --outs=p0,p1,p2 --algo=acd > /dev/null; done ) 2>&1 | sed -n 's/^real/  real/p'
done
exit $bad
