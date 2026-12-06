#!/bin/bash

# Builds one test in the devel-tests preset (build/devel), then runs it under
# ctest; the options after the name go to ctest.
# Usage: ./dev test <test_name> [ctest_options]
# Examples:
#   ./dev test test_bool
#   ./dev test test_integration-ba_types_inference
#   ./dev test test_repl-cnf_cmd
#   ./dev test test_api-tref_api

source "$(dirname "${BASH_SOURCE[0]}")/env"
cd "${REPO_ROOT}" || exit 1

TEST_CMD="test"
TEST_OPTS_LABEL="ctest_options"
TEST_PRESET="devel-tests"
source "$(dirname "${BASH_SOURCE[0]}")/test_common"

echo ""
echo "Running test: $TEST_NAME"
echo ""

ctest --preset "${TEST_PRESET}" --output-on-failure -R "${TEST_REGEX}" "$@"
exit $?
