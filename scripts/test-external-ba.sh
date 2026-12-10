#!/usr/bin/env bash
# Proves a Boolean algebra living outside src/ can join the pack.
#
# Configures a build whose pack is tau,sbf,ext -- where "ext" is registered
# from tests/external_ba/register.cmake -- builds the tau CLI, and checks the
# binary reports the algebra and parses one of its constants.
#
# Usage: scripts/test-external-ba.sh [build-dir] [jobs]

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${1:-$root/build/external-ba}"
jobs="${2:-4}"
register="$root/tests/external_ba/register.cmake"

generator="Unix Makefiles"
if command -v ninja > /dev/null 2>&1 \
		|| command -v ninja-build > /dev/null 2>&1; then
	generator="Ninja"
fi

# CC/CXX in the environment win; otherwise clang when it is on PATH.
compiler_args=()
if [ -n "${CXX:-}" ]; then
	compiler_args=(-DCMAKE_C_COMPILER="${CC:-gcc}" -DCMAKE_CXX_COMPILER="$CXX")
elif command -v clang++ > /dev/null 2>&1 \
		&& command -v clang > /dev/null 2>&1; then
	compiler_args=(-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++)
fi

echo "== configuring $build with the out-of-tree BA using $generator"
cmake --fresh -S "$root" -B "$build" -G "$generator" \
	${compiler_args[@]+"${compiler_args[@]}"} \
	-DCMAKE_BUILD_TYPE=Devel \
	-DTAU_BUILD_EXECUTABLE=ON \
	-DTAU_BUILD_TESTS=ON \
	-DTAU_EXTERNAL_BAS="$register" \
	-DTAU_BAS=tau,sbf,ext

pack_header="$build/generated/include/tau_pack.h"
echo "== checking the generated pack"
grep -q 'TAU_PACK_HAS_BA_EXT' "$pack_header" \
	|| { echo "FAIL: no TAU_PACK_HAS_BA_EXT in $pack_header"; exit 1; }
grep -q 'ext_ba' "$pack_header" \
	|| { echo "FAIL: ext_ba missing from the pack node type"; exit 1; }

echo "== building the tau CLI and every suite the pack can run"
cmake --build "$build" -j"$jobs"

echo "== checking the contract suites are among what the pack runs"
n="$(ctest --test-dir "$build" -N | grep -c 'test_ba_conformance\|test_ba_pack_traits\|test_ba_descriptor_pack$')"
[ "$n" -eq 3 ] || { echo "FAIL: expected the 3 contract suites, ctest lists $n"; exit 1; }

echo "== running every suite the pack can run"
# each suite gates itself on the algebras it declares, so a three-BA pack runs
# what is pack-agnostic plus what names only sbf, tau or ext -- including the
# conformance suite, which checks ext against the descriptor contract, and the
# REPL cases, which are the only ones exercising the CLI with ext in the pack
ctest --test-dir "$build" -j"$jobs" --timeout 600 --output-on-failure \
	|| { echo "FAIL: the out-of-tree BA does not pass the pack's suites"; exit 1; }

echo "== smoke-running the binary"
out="$(printf 'sat {1}:ext = {1}:ext.\nq\n' | "$build/tau" 2>&1)"
echo "$out" | sed 's/\x1b\[[0-9;]*m//g' | grep -q ': T' \
	|| { echo "FAIL: external BA constant did not evaluate"; echo "$out"; exit 1; }

echo "== smoke-testing the external BA's own option"
out="$("$build/tau" -e 'set ext-probe on. get ext-probe' -S trace 2>&1)"
# get prints a flag as true or false, whatever word set it
echo "$out" | sed 's/\x1b\[[0-9;]*m//g' | grep -q 'ext-probe: true' \
	|| { echo "FAIL: external BA option did not round-trip"; echo "$out"; exit 1; }

echo "PASS: out-of-tree BA 'ext' built into the pack and answered a query"
