#!/bin/bash
# binding-python-pass.sh <preset> <python minor> [-D... ]
#
# Runs the nanobind binding tests of a built <preset> tree again under
# another Python minor (3.14 or 3.15). It makes that venv with
# dep-python-venv, reconfigures the tree with --keep-cache for the new
# interpreter, rebuilds the binding module alone and runs the
# binding-python-test_* tests with the test preset of the same name.
# Extra -D options go to the configure.
#
# The tree stays configured for the new interpreter afterwards. The venv is
# not handed to later CI steps: TAU_PYTHON and PATH keep the venv of the
# main suite.
set -euo pipefail

if [ $# -lt 2 ]; then
	echo "usage: binding-python-pass.sh <preset> <python minor> [-D...]" >&2
	exit 2
fi
preset="$1"
version="$2"
shift 2

cd "$(dirname "${BASH_SOURCE[0]}")/../.."

py="$(GITHUB_ENV= GITHUB_PATH= ./dev dep-python-venv -DTAU_PYTHON_VERSION="${version}" | tail -n 1)"
echo "binding-python-pass: Python ${version} at ${py}"

TAU_PYTHON="${py}" ./dev preset "${preset}" --keep-cache --target tau_nanobind \
	-DTAU_PYTHON_VERSION="${version}" -DPython_EXECUTABLE="${py}" "$@"

TAU_PYTHON="${py}" ctest --preset "${preset}" -R '^binding-python-test_' --output-on-failure \
	--no-tests=error
