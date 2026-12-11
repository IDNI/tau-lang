#!/bin/bash
# install-ccache-macos.sh
#
# Installs the pinned ccache release for macOS on a GitHub runner: puts
# ccache on PATH for the later steps and sets CCACHE_DIR to ~/.ccache. The
# release binary is universal (x86_64 and arm64) and links only system
# libraries. brew must not install it: on macos-15-intel, brew builds the
# dependencies of ccache from source when they have no bottle, LLVM among
# them, which outlasts the job.
set -euo pipefail

version=4.14.3
sha=764dd2a8100ff83e6bbd7b9a1e2016cc401be34bee8a70ea99698186622c34d5

name="ccache-${version}-darwin"
base="${RUNNER_TEMP:-$HOME}"
dest="${base}/${name}"
tarball="${dest}.tar.gz"
curl -fsSL -o "$tarball" \
	"https://github.com/ccache/ccache/releases/download/v${version}/${name}.tar.gz"
echo "${sha}  ${tarball}" | shasum -a 256 -c -
tar -xzf "$tarball" -C "$base"
"${dest}/ccache" --version | head -n 1

mkdir -p "$HOME/.ccache"
echo "$dest" >> "$GITHUB_PATH"
echo "CCACHE_DIR=$HOME/.ccache" >> "$GITHUB_ENV"
