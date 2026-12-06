#!/bin/bash

# The coverage report: the coverage preset (gcc with --coverage, in
# build/coverage-gcc), its tests, then lcov and genhtml into
# build/coverage-gcc/coverage. A failing test still leaves its coverage, so the
# report is made whatever the tests answer, and the script exits with their
# status. The -D options reach every step. A coverage compile takes about
# twice the memory of a release one: -DTAU_BUILD_JOBS=N lowers the build jobs.
#
#   ./dev coverage [<CMAKE_OPTIONS>]

source "$(dirname "${BASH_SOURCE[0]}")/env"
cd "${REPO_ROOT}" || exit 1

"${REPO_ROOT}/dev" preset coverage "$@" || exit $?
"${REPO_ROOT}/dev" preset coverage run --keep-cache --configure-only "$@"
status=$?
"${REPO_ROOT}/dev" preset coverage --keep-cache --target coverage "$@" || exit $?
exit $status
