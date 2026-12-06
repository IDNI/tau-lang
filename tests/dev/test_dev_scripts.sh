#!/bin/bash
# Checks ./dev and the scripts it runs without building anything. cmake runs
# for real only in script mode (-P) and as a tool (-E); every configure, build
# and ctest run, and every git, docker, gdb, make and ninja call, goes to a stub
# that records it. Each case runs ./dev from a scratch directory, not from the
# repository root.
#
#   test_dev_scripts.sh <source dir> <cmake>

set -u

if [ $# -ne 2 ]; then
	echo "usage: $0 <source dir> <cmake>" >&2
	exit 2
fi
ROOT="$(cd "$1" && pwd)"
REAL_CMAKE="$2"
SCRATCH="$(mktemp -d "${TMPDIR:-/tmp}/tau-dev-scripts.XXXXXX")"
trap 'rm -rf "$SCRATCH"' EXIT
STUBS="$SCRATCH/bin"
LOG="$SCRATCH/log"
OUT="$SCRATCH/out"
PREFIX="$SCRATCH/prefix"
mkdir -p "$STUBS" "$SCRATCH/cwd" "$PREFIX"

# cmake: script mode and -E run the real one, whose lines end in a carriage
# return as on Windows when TAU_TEST_CRLF is set; a configure or a build is
# recorded with the environment it would see.
cat > "$STUBS/cmake" <<'EOF'
#!/bin/bash
for arg in "$@"; do
	case "$arg" in
		-P|-E)
			if [ -n "${TAU_TEST_CRLF:-}" ]; then
				"$TAU_TEST_REAL_CMAKE" "$@" | awk '{ printf "%s\r\n", $0 }'
				exit "${PIPESTATUS[0]}"
			fi
			exec "$TAU_TEST_REAL_CMAKE" "$@"
			;;
	esac
done
{
	printf 'cmake'
	printf ' %s' "$@"
	printf ' | TAU_PYTHON=%s TAU_BUILD_JOBS=%s VERBOSE=%s\n' \
		"${TAU_PYTHON-<unset>}" "${TAU_BUILD_JOBS-<unset>}" "${VERBOSE-<unset>}"
} >> "$TAU_TEST_LOG"
EOF
for tool in ctest git docker gdb make ninja; do
	cat > "$STUBS/$tool" <<EOF
#!/bin/bash
{
	printf '%s' "$tool"
	printf ' %s' "\$@"
	printf ' | LD_LIBRARY_PATH=%s\n' "\${LD_LIBRARY_PATH-<unset>}"
} >> "\$TAU_TEST_LOG"
EOF
done
# ctest -N -V lists a test with its command line, as a REPL case has it.
cat >> "$STUBS/ctest" <<'EOF'
for arg in "$@"; do
	if [ "$arg" = -N ]; then
		echo '1: Test command: /bin/sh "-c" "stub-repl-case --flag"'
	fi
done
EOF
chmod +x "$STUBS"/*

# fake_python <path> <major> <minor>: an interpreter that answers the version
# probes of dep_python as Python <major>.<minor>.
fake_python() {
	mkdir -p "$(dirname "$1")"
	cat > "$1" <<EOF
#!/bin/sh
case "\$*" in
	*"!= ($2, $3)"*) exit 0 ;;
	*"!= ("*) exit 1 ;;
esac
exit 0
EOF
	chmod +x "$1"
}

# Runs ./dev with the stubs first on PATH, from the scratch directory, with the
# job figures of a fixed machine; stdout and stderr go to $OUT.
run_dev() {
	: > "$LOG"
	(
		cd "$SCRATCH/cwd" || exit 1
		env -u TAU_PYTHON -u TAU_BUILD_JOBS -u TAU_HEAVY_JOBS -u TAU_TEST_JOBS \
			-u TAU_JOBS_MAX -u TAU_COMPILE_TEST_CORES -u TAU_COMPILE_TEST_MEMORY_MB \
			-u TAU_HEAVY_JOB_MEMORY_MB -u TAU_LIGHT_JOB_MEMORY_MB \
			-u TAU_BUILD_PEAK_BASE_MB -u TAU_BUILD_PEAK_JOB_MB \
			-u TAU_TEST_JOB_MEMORY_MB -u VERBOSE \
			PATH="$STUBS:$PATH" \
			TAU_TEST_LOG="$LOG" TAU_TEST_REAL_CMAKE="$REAL_CMAKE" \
			TAU_SHARED_PREFIX="$PREFIX" \
			TAU_JOBS_CORES=8 TAU_BUILD_MEMORY_MB=40000 TAU_JOBS_COMPILER=gcc \
			TAU_HOST_RESERVE_CORES=0 \
			${TAU_TEST_ENV[@]+"${TAU_TEST_ENV[@]}"} \
			"$ROOT/dev" "$@"
	) > "$OUT" 2>&1 < /dev/null
}

failures=0
# check <case> <what> <command...>: a failed command fails the case and shows
# what ./dev printed and what the stubs recorded.
check() {
	local name="$1" what="$2"
	shift 2
	if "$@"; then
		echo "ok   $name: $what"
	else
		echo "FAIL $name: $what"
		echo "---- output"
		cat "$OUT"
		echo "---- recorded calls"
		cat "$LOG"
		echo "----"
		failures=$((failures + 1))
	fi
}
out_has() { grep -q -e "$1" "$OUT"; }
out_lacks() { ! grep -q -e "$1" "$OUT"; }
log_has() { grep -q -e "$1" "$LOG"; }
log_lacks() { ! grep -q -e "$1" "$LOG"; }
# log_before <first> <then>: a call matching <first> is recorded before the
# first call matching <then>.
log_before() {
	local a b
	a="$(grep -n -e "$1" "$LOG" | head -n 1 | cut -d: -f1)"
	b="$(grep -n -e "$2" "$LOG" | head -n 1 | cut -d: -f1)"
	[ -n "$a" ] && [ -n "$b" ] && [ "$a" -lt "$b" ]
}

TAU_TEST_ENV=()

# ./dev from another directory still finds its scripts and the parser's devrc.
run_dev help
check dev_elsewhere "help lists the scripts" out_has "$(printf '^\tpreset$')"
run_dev no-such-script
check dev_elsewhere "an unknown script is reported" \
	out_has "'scripts/no-such-script.sh' not found"
check dev_elsewhere "the current directory gets no submodule update" \
	out_lacks "Initializing parser submodule"

# -v of ./dev preset reaches the build, which reads VERBOSE.
run_dev preset release-tau -v --target tau
check verbose "the build sees VERBOSE with -v" \
	log_has '^cmake --build --preset release-tau .*VERBOSE=1$'
run_dev preset release-tau --target tau
check verbose "the build sees no VERBOSE without -v" \
	log_has '^cmake --build --preset release-tau .*VERBOSE=<unset>$'

# Runs a function of scripts/env with the stubs first on PATH; its output goes
# to $OUT.
run_env_function() {
	env PATH="$STUBS:$PATH" TAU_TEST_LOG="$LOG" TAU_TEST_REAL_CMAKE="$REAL_CMAKE" \
		${TAU_TEST_ENV[@]+"${TAU_TEST_ENV[@]}"} \
		bash -c 'source "$1/scripts/env" && shift && "$@"' _ "$ROOT" "$@" \
		> "$OUT" 2>&1 < /dev/null
}

# A preset's build folder comes from CMakePresets.json, whatever its name.
for entry in release-gcc-tests:release-gcc release-gcc-tau:release-gcc \
		release-gcc-all:release-gcc debug-gcc-tests:debug-gcc \
		debug-gcc-tau:debug-gcc debug-gcc-all:debug-gcc \
		devel-gcc-tests:devel-gcc devel-gcc-tau:devel-gcc \
		devel-gcc-all:devel-gcc relwithdebinfo-tests-nobv:relwithdebinfo-nobv \
		relwithdebinfo-tests-bvonly:relwithdebinfo-bvonly \
		relwithdebinfo-gcc-tests:relwithdebinfo-gcc \
		relwithdebinfo-gcc-tau:relwithdebinfo-gcc \
		relwithdebinfo-gcc-all:relwithdebinfo-gcc; do
	run_env_function preset_binary_dir "${entry%%:*}"
	check preset_folder "${entry%%:*} builds in build/${entry#*:}" \
		out_has "^build/${entry#*:}\$"
done

# run runs the tests of a preset that has a test preset, coverage among them,
# and otherwise the tau of the preset's own folder.
run_dev preset coverage run
check run "coverage run runs its tests" log_has '^ctest --preset coverage '
run_dev preset relwithdebinfo-gcc-tau run -- --version
check run "a preset without tests runs the tau of its folder" \
	out_has '^Running build/relwithdebinfo-gcc/tau$'
check run "a preset without tests runs no ctest" log_lacks '^ctest '
# The native cmake of Windows ends its lines with a carriage return.
TAU_TEST_ENV=(TAU_TEST_CRLF=1)
run_dev preset coverage run
check run "with carriage returns, coverage run still runs its tests" \
	log_has '^ctest --preset coverage '
run_env_function preset_binary_dir release-gcc-tau
check run "with carriage returns, the folder has none" \
	out_has '^build/release-gcc$'
TAU_TEST_ENV=()

# The build jobs ./dev preset prints are the ones the build and the configure
# take: -DTAU_BUILD_JOBS=0 asks for the computed count.
run_dev preset release-tau -DTAU_BUILD_JOBS=0
printed="$(sed -n 's/^Jobs: build \([0-9][0-9]*\),.*/\1/p' "$OUT")"
check jobs "the build jobs are printed" test -n "$printed"
check jobs "the build runs with the printed count" \
	log_has "^cmake --build --preset release-tau -- -j $printed "
check jobs "the configure gets the printed count" \
	log_has "^cmake --fresh --preset release-tau .*TAU_BUILD_JOBS=$printed VERBOSE"
check jobs "the configure cache gets no 0" log_lacks 'TAU_BUILD_JOBS:STRING=0'
run_dev preset release-tau -DTAU_BUILD_JOBS=5
check jobs "a positive count is kept" \
	log_has '^cmake --build --preset release-tau -- -j 5 '
check jobs "a positive count reaches the configure cache" \
	log_has '^cmake --fresh --preset release-tau .*-DTAU_BUILD_JOBS:STRING=5 '
run_dev preset release-tau --keep-cache
check jobs "without a count a kept cache loses its old one" \
	log_has '^cmake --preset release-tau .*-DTAU_BUILD_JOBS:STRING= '

# ./dev coverage builds the coverage preset, runs its tests, then the report.
run_dev coverage
check coverage "it builds the coverage preset" \
	log_has '^cmake --build --preset coverage -- '
check coverage "it runs the tests of the preset" \
	log_before '^cmake --build --preset coverage -- ' '^ctest --preset coverage '
check coverage "it builds the report after the tests" \
	log_before '^ctest --preset coverage ' \
		'^cmake --build --preset coverage --target coverage '
check coverage "it runs no make of a legacy folder" log_lacks '^make '

# ./dev clang does not wrap docker, whose images pick their compilers.
run_dev clang docker build
check clang_docker "the refusal names the reason" \
	out_has 'the docker images build with the compilers of their presets'
check clang_docker "no image build starts" log_lacks '^docker '

# The docker help lists each action of docker.sh's case, and no other.
run_dev docker help
actions="$(sed -n 's/^[[:space:]]*"\([a-z0-9-]*\)")$/\1/p' "$ROOT/scripts/docker.sh" \
	| grep -v '^help$' | LC_ALL=C sort)"
listed="$(sed -n 's/^  \([a-z0-9-]*\) *- .*/\1/p' "$OUT" | LC_ALL=C sort)"
check docker_help "the help lists actions" test -n "$listed"
check docker_help "the help lists every action and no other" \
	test "$actions" = "$listed"

# The configure gets the interpreter of the binding's version, from the venv
# ./dev dep-python-venv makes, even with an older venv beside it.
version="$(sed -n 's/^set(TAU_PYTHON_VERSION "\([0-9][0-9]*\.[0-9][0-9]*\)".*/\1/p' \
	"$ROOT/bindings/python/nanobind/CMakeLists.txt")"
major="${version%%.*}"
minor="${version#*.}"
venv="$PREFIX/py${major}${minor}/bin/python3"
fake_python "$PREFIX/py312/bin/python3" 3 12
fake_python "$venv" "$major" "$minor"
run_dev preset release-all --configure-only
check python "the configure gets the venv of the binding's version" \
	log_has "^cmake --fresh --preset release-all .*-DPython3_EXECUTABLE=$venv .*TAU_PYTHON=$venv "
TAU_TEST_ENV=("TAU_PYTHON=$PREFIX/own/bin/python3")
fake_python "$PREFIX/own/bin/python3" "$major" "$minor"
run_dev preset release-all --configure-only
check python "a TAU_PYTHON of the environment stays" \
	log_has "^cmake --fresh --preset release-all .*TAU_PYTHON=$PREFIX/own/bin/python3 "
TAU_TEST_ENV=()

# ./dev test builds what a test runs in devel-tests and runs it under ctest:
# a REPL case builds tau, a suite its target, a shard its suite.
run_dev test test_repl-cnf_cmd
check test "a REPL case builds tau in devel-tests" \
	log_has '^cmake --build --preset devel-tests --target tau '
check test "a REPL case runs under the ctest of devel-tests" \
	log_has '^ctest --preset devel-tests --output-on-failure -R ^test_repl-cnf_cmd(-\[0-9\]+)?\$ '
check test "nothing builds in a legacy folder" log_lacks 'build-Debug'
run_dev test test_bool
check test "a suite builds its own target" \
	log_has '^cmake --build --preset devel-tests --target test_bool '
run_dev test test_ltl_aba-1
check test "a shard builds its suite" \
	log_has '^cmake --build --preset devel-tests --target test_ltl_aba '

# ./dev gdb builds in debug-tests and runs the command ctest has for a case.
run_dev gdb test_repl-cnf_cmd
check gdb "a REPL case builds tau in debug-tests" \
	log_has '^cmake --build --preset debug-tests --target tau '
check gdb "gdb runs the command line of the case" \
	log_has '^gdb --args stub-repl-case --flag '
check gdb "gdb gets no cvc5 folder of the old layout" log_lacks 'cvc5/dist'
run_dev gdb test_bool
check gdb "a suite builds its own target in debug-tests" \
	log_has '^cmake --build --preset debug-tests --target test_bool '

# An arm64 cross preset takes the target venv, else none, which leaves the
# interpreter to the multiarch fallback of the toolchain.
case "$(uname -m)" in
	aarch64|arm64) ;;
	*)
		target_venv="$PREFIX/py${major}${minor}-aarch64/bin/python3"
		fake_python "$target_venv" "$major" "$minor"
		run_dev preset release-arm64-all --configure-only
		check python_cross "an arm64 cross preset takes the target venv" \
			log_has "^cmake --fresh --preset release-arm64-all .*TAU_PYTHON=$target_venv "
		rm -f "$target_venv"
		run_dev preset release-arm64-all --configure-only
		check python_cross "without a target venv TAU_PYTHON is empty" \
			log_has "^cmake --fresh --preset release-arm64-all .*TAU_PYTHON= "
		;;
esac

if [ "$failures" -ne 0 ]; then
	echo "$failures check(s) failed"
	exit 1
fi
echo "every check passed"
