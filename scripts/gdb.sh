#!/bin/bash

# Builds one test in the debug-tests preset (build/debug), then runs it under
# gdb; the options after the name go to gdb. A REPL case runs the command line
# ctest has for it.
# Usage: ./dev gdb <test_name> [gdb_options]
# Examples:
#   ./dev gdb test_bool
#   ./dev gdb test_integration-ba_types_inference
#   ./dev gdb test_repl-cnf_cmd
#   ./dev gdb test_api-tref_api

source "$(dirname "${BASH_SOURCE[0]}")/env"
cd "${REPO_ROOT}" || exit 1

TEST_CMD="gdb"
TEST_OPTS_LABEL="gdb_options"
TEST_PRESET="debug-tests"
test_common_usage_extra() {
	echo ""
}
source "$(dirname "${BASH_SOURCE[0]}")/test_common"

echo ""
echo "Running test with GDB: $TEST_NAME"
echo ""

if [[ "$TEST_NAME" =~ ^test_repl- ]]; then
	cmd=$(ctest --preset "${TEST_PRESET}" --output-on-failure -N -V -R "^${TEST_NAME}$" | grep "Test command: " | sed 's/.*"-c"[[:space:]]*//; s/^"//; s/"$//')
	# $cmd is a shell command line from ctest and may contain quoted
	# arguments with spaces, so it stays inside the script text for the
	# inner shell to parse. The extra gdb options arrive as positional
	# parameters through "$@".
	bash -c "gdb --args $cmd \"\$@\"" bash "$@"
	exit $?
fi

TEST_EXECUTABLE="./$(preset_binary_dir "${TEST_PRESET}")/${TEST_TARGET}"
if [ -z "$TEST_TARGET" ] || [ ! -f "$TEST_EXECUTABLE" ]; then
	echo "Error: no test executable for $TEST_NAME at $TEST_EXECUTABLE"
	exit 1
fi

gdb --args "$TEST_EXECUTABLE" "$@"
exit $?
