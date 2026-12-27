#!/bin/bash
# The Spot CLI package for darwin-x86_64.
# scripts/dep/common/spot.sh holds the shared recipe.

set -u

DEP_FILE_TARGET=darwin-x86_64
DEP_RECIPE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"

# Spot's configure turns frame pointers off. For such a function the x86_64
# unwinder reads the stack size from a sub instruction, which a stack probe
# (over 4 KiB of stack) replaces: an exception through it crashes the tool.
_dep_spot_target_setup() {
	DEP_SPOT_CFLAGS="${DEP_SPOT_CFLAGS} -fno-stack-check"
	DEP_SPOT_CXXFLAGS="${DEP_SPOT_CXXFLAGS} -fno-stack-check"
}

source "$(dirname "${BASH_SOURCE[0]}")/../common/spot.sh"
