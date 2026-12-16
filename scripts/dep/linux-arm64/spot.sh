#!/bin/bash
# The Spot CLI package for linux-arm64.
# scripts/dep/common/spot.sh holds the shared recipe.

set -u

DEP_FILE_TARGET=linux-arm64
DEP_RECIPE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"

# A cross build from x86 configures without --host, so libtool would pick the
# host strip, which cannot read the aarch64 tools.
_dep_spot_target_setup() {
	if dep_target_is_cross linux-arm64; then
		export STRIP=aarch64-linux-gnu-strip
	fi
}

source "$(dirname "${BASH_SOURCE[0]}")/../common/spot.sh"
