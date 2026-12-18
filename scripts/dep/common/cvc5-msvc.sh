#!/bin/bash
# The MSVC body of the cvc5 producer. A scripts/dep/windows-*-msvc/cvc5.sh
# sets DEP_CVC5_MSVC_LLVM_ARCH (its folder under VC/Tools/Llvm/) and
# DEP_CVC5_MSVC_GMP_TRIPLET (its vcpkg triplet), sources this file, then
# scripts/dep/common/cvc5.sh.
#
# cvc5 does not build with cl.exe, so the clang-cl of the Visual Studio install
# builds it, with the MSVC ABI, the VS STL and the /MD runtime. The id records
# that builder and its own flags.
#
# cvc5 downloads neither CaDiCaL nor GMP here. CaDiCaL builds from the pinned
# closure archive with cmake/cvc5-msvc/cadical.cmake, and GMP comes from vcpkg
# at a pinned commit, built by the same clang-cl, because gmpxx is C++ of the
# MSVC ABI. GMP is a DLL, never a static library in cvc5.dll, and it ships in
# bin beside cvc5.dll.

if [ -z "${DEP_CVC5_MSVC_LLVM_ARCH:-}" ] || [ -z "${DEP_CVC5_MSVC_GMP_TRIPLET:-}" ]; then
	echo "dep-cvc5: the target script sets no DEP_CVC5_MSVC_LLVM_ARCH or DEP_CVC5_MSVC_GMP_TRIPLET" >&2
	exit 2
fi

DEP_RECIPE_MSVC="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"

CVC5_MSVC_VCPKG_REPO="https://github.com/microsoft/vcpkg.git"
# The vcpkg commit whose gmp port is 6.3.0, port-version 5.
CVC5_MSVC_VCPKG_COMMIT="e06564091c10e0b042900800c9fd48aad7f00643"
# The release triplet: tau links the release GMP only.
CVC5_MSVC_GMP_PORT="gmp:${DEP_CVC5_MSVC_GMP_TRIPLET}"
CVC5_MSVC_GMP_VERSION="6.3.0#5"
# cvc5 keys its Windows code on the MinGW macro __WIN32__. The flags hold no
# path: the compat header and the unistd.h and getopt.h shims reach clang-cl
# through CL, and their hashes are id fields.
CVC5_MSVC_FLAGS="-D__WIN32__ -w"

# No system GMP serves this target: the prebuild step installs the vcpkg one.
_dep_cvc5_gmp_header() {
	return 0
}

# The clang-cl of the Visual Studio install, not the first one on PATH: a
# standalone LLVM changes with the runner image, and the VS copy matches the
# STL headers that cl.exe uses.
_dep_cvc5_vs_clang_cl() {
	local vswhere vs
	vswhere="/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"
	[ -x "$vswhere" ] || vswhere="$(command -v vswhere.exe 2>/dev/null || true)"
	[ -n "$vswhere" ] || return 1
	vs="$("$vswhere" -latest -products '*' \
		-requires Microsoft.VisualStudio.Component.VC.Llvm.Clang \
		-property installationPath 2>/dev/null | tr -d '\r' | head -n 1)"
	[ -n "$vs" ] || return 1
	vs="$(cygpath -m "$vs")"
	[ -f "${vs}/VC/Tools/Llvm/${DEP_CVC5_MSVC_LLVM_ARCH}/bin/clang-cl.exe" ] || return 1
	printf '%s' "${vs}/VC/Tools/Llvm/${DEP_CVC5_MSVC_LLVM_ARCH}/bin/clang-cl.exe"
}

_dep_cvc5_target_setup() {
	local _clang_cl
	if [ -n "$CVC5_CMAKE_PREFIX" ]; then
		echo "dep-cvc5: ${DEP_FILE_TARGET} builds its own CaDiCaL and GMP; remove -DCVC5_CMAKE_PREFIX" >&2
		exit 2
	fi
	if ! _clang_cl="$(_dep_cvc5_vs_clang_cl)"; then
		echo "dep-cvc5: no Visual Studio clang-cl found; install the VS component Microsoft.VisualStudio.Component.VC.Llvm.Clang" >&2
		exit 2
	fi
	CVC5_MSVC_DIR="${DEV_ROOT}/cmake/cvc5-msvc"
	DEP_CVC5_CC="$_clang_cl"
	DEP_CVC5_CXX="$_clang_cl"
	DEP_CVC5_CFLAGS="$CVC5_MSVC_FLAGS"
	DEP_CVC5_CXXFLAGS="$CVC5_MSVC_FLAGS"
	DEP_CVC5_GMP_SOURCE="vcpkg"
	DEP_CVC5_GMP_VERSION="$CVC5_MSVC_GMP_VERSION"
	DEP_CVC5_GENERATOR="Ninja"
	# clang-cl takes no flag-encoded path map; the install-time rewrite covers it.
	DEP_CVC5_PREFIX_MAP=OFF
	# clang-cl reaches CMake only as CC/CXX: configure.sh splits a -D value at
	# spaces, and clang-cl sits under "Program Files".
	# The try_run version checks of cvc5 link the Release CaDiCaL and GMP, so
	# they build in Release too.
	_DEP_CVC5_TARGET_ARGS=(--ninja production -DCMAKE_TRY_COMPILE_CONFIGURATION=Release)
	# CMake reads the toolchain file from the environment, so its path stays
	# out of the id; cmake/cvc5-msvc/toolchain.cmake says why it is there.
	_DEP_CVC5_COMPILER_ENV=(CC="$DEP_CVC5_CC" CXX="$DEP_CVC5_CXX"
		CMAKE_TOOLCHAIN_FILE="$(cygpath -m "${CVC5_MSVC_DIR}/toolchain.cmake")")
}

# The builder, the vcpkg pin and the files of cmake/cvc5-msvc/ change the
# package, so each is an id field, the overlay triplet of the target and the
# clang-cl toolchain it chainloads included.
_dep_cvc5_target_fields() {
	local compat unistd getopt cadical toolchain triplet gmp_toolchain
	triplet="$(dep_sha256 "${CVC5_MSVC_DIR}/triplets/${DEP_CVC5_MSVC_GMP_TRIPLET}.cmake")" || return 1
	gmp_toolchain="$(dep_sha256 "${CVC5_MSVC_DIR}/vcpkg-clang-cl.cmake")" || return 1
	compat="$(dep_sha256 "${CVC5_MSVC_DIR}/compat.h")" || return 1
	unistd="$(dep_sha256 "${CVC5_MSVC_DIR}/include/unistd.h")" || return 1
	getopt="$(dep_sha256 "${CVC5_MSVC_DIR}/include/getopt.h")" || return 1
	cadical="$(dep_sha256 "${CVC5_MSVC_DIR}/cadical.cmake")" || return 1
	toolchain="$(dep_sha256 "${CVC5_MSVC_DIR}/toolchain.cmake")" || return 1
	printf '%s\n' \
		"builder=clang-cl" \
		"vcpkg_repo=${CVC5_MSVC_VCPKG_REPO}" \
		"vcpkg_commit=${CVC5_MSVC_VCPKG_COMMIT}" \
		"gmp_port=${CVC5_MSVC_GMP_PORT}" \
		"msvc_compat_h_hash=${compat}" \
		"msvc_unistd_h_hash=${unistd}" \
		"msvc_getopt_h_hash=${getopt}" \
		"msvc_cadical_cmake_hash=${cadical}" \
		"msvc_toolchain_cmake_hash=${toolchain}" \
		"msvc_gmp_triplet_hash=${triplet}" \
		"msvc_gmp_toolchain_hash=${gmp_toolchain}"
}

# A unique folder with a short path for the vcpkg tree and the CaDiCaL build.
# Under the staging folder, their build paths pass the 260 characters cl.exe
# accepts.
_dep_cvc5_msvc_short_dir() {
	local base="${TMPDIR:-/tmp}"
	if [ -n "${RUNNER_TEMP:-}" ]; then
		base="$(cygpath -u "$RUNNER_TEMP")" || return 1
	fi
	mktemp -d "${base}/cvc5.XXXXXX"
}

# Overwrite <root> in every file under <dir> with '@' of the same length. The
# install step masks the staging paths the same way, but <root> is outside them.
# A temporary folder can reach here under its 8.3 name, and the tools write
# the long one.
_dep_cvc5_msvc_mask_path() {
	local root="$1" dir="$2"
	"$DEP_PYTHON" - "$dir" "$root" "$(cygpath -w "$root")" "$(cygpath -m "$root")" \
		"$(cygpath -wl "$root")" "$(cygpath -ml "$root")" <<'PY'
import os
import sys
top, *roots = sys.argv[1:]
olds = sorted({r.encode() for r in roots if r}, key=len, reverse=True)
for dirpath, _dirs, files in os.walk(top):
	for name in files:
		path = os.path.join(dirpath, name)
		with open(path, 'rb') as fh:
			data = fh.read()
		new = data
		for old in olds:
			new = new.replace(old, b'@' * len(old))
		if new != data:
			with open(path, 'wb') as fh:
				fh.write(new)
PY
}

# GMP from vcpkg into <deps>, with the vcpkg checkout in <vcpkg>. The overlay
# triplets of cmake/cvc5-msvc/triplets build it with the Visual Studio
# clang-cl; it runs before CL is set for the cvc5 build.
_dep_cvc5_msvc_gmp() {
	local vcpkg="$1" deps="$2" installed lib
	# Git for Windows refuses a path over 260 characters without core.longpaths.
	git init -q "$vcpkg" \
		&& git -C "$vcpkg" config core.longpaths true \
		&& git -C "$vcpkg" remote add origin "$CVC5_MSVC_VCPKG_REPO" \
		&& git -C "$vcpkg" fetch -q --depth 1 origin "$CVC5_MSVC_VCPKG_COMMIT" \
		&& git -C "$vcpkg" checkout -q FETCH_HEAD \
		|| { echo "dep-cvc5: cannot fetch vcpkg ${CVC5_MSVC_VCPKG_COMMIT}" >&2; return 1; }
	( cd "$vcpkg" && cmd.exe //c "$(cygpath -w "${vcpkg}/bootstrap-vcpkg.bat")" -disableMetrics ) \
		|| { echo "dep-cvc5: vcpkg bootstrap failed" >&2; return 1; }
	# The runner's own VCPKG_ROOT must not redirect this pinned checkout, and
	# Git Bash must not rewrite the port:triplet argument as a path list. A
	# GMP from vcpkg's binary cache carries the paths of the build that made it.
	# The gmp port needs itself as a host tool. The same host triplet builds it once.
	# The overlay triplets replace vcpkg's x64 one and give the release-only
	# arm64 one vcpkg lacks, both with the clang-cl toolchain.
	( cd "$vcpkg" && env -u VCPKG_ROOT VCPKG_DISABLE_METRICS=1 MSYS2_ARG_CONV_EXCL='*' \
		VCPKG_BINARY_SOURCES=clear ./vcpkg.exe install "$CVC5_MSVC_GMP_PORT" \
		--host-triplet="${CVC5_MSVC_GMP_PORT#*:}" \
		--overlay-triplets="$(cygpath -w "${CVC5_MSVC_DIR}/triplets")" ) \
		|| { echo "dep-cvc5: vcpkg install ${CVC5_MSVC_GMP_PORT} failed" >&2; return 1; }
	installed="${vcpkg}/installed/${CVC5_MSVC_GMP_PORT#*:}"
	mkdir -p "${deps}/include" "${deps}/lib" "${deps}/bin" || return 1
	cp "${installed}"/include/gmp*.h "${deps}/include/" \
		|| { echo "dep-cvc5: no GMP headers under ${installed}/include" >&2; return 1; }
	cp "${installed}"/lib/*.lib "${deps}/lib/" \
		|| { echo "dep-cvc5: no GMP libraries under ${installed}/lib" >&2; return 1; }
	cp "${installed}"/bin/*gmp*.dll "${deps}/bin/" \
		|| { echo "dep-cvc5: no GMP DLL under ${installed}/bin" >&2; return 1; }
	# The GMP source license files, else the vcpkg copyright file that joins them.
	local licenses=("${vcpkg}"/buildtrees/gmp/src/*/COPYING*)
	[ -f "${licenses[0]}" ] || licenses=("${installed}/share/gmp/copyright")
	mkdir -p "${deps}/share/licenses/gmp" \
		&& cp "${licenses[@]}" "${deps}/share/licenses/gmp/" \
		|| { echo "dep-cvc5: no GMP license file under ${vcpkg}" >&2; return 1; }
	# cvc5's FindGMP asks for gmp and gmpxx, which MSVC finds as gmp.lib and
	# gmpxx.lib only.
	for lib in gmp gmpxx; do
		if [ ! -f "${deps}/lib/${lib}.lib" ] && [ -f "${deps}/lib/lib${lib}.lib" ]; then
			cp "${deps}/lib/lib${lib}.lib" "${deps}/lib/${lib}.lib" || return 1
		fi
		if [ ! -f "${deps}/lib/${lib}.lib" ]; then
			echo "dep-cvc5: vcpkg gave no ${lib}.lib" >&2
			return 1
		fi
	done
}

# CaDiCaL from the pinned closure archive into <deps>, built in <cadical_build>.
# The archive stays under the cvc5 build tree, where the closure check reads it.
_dep_cvc5_msvc_cadical() {
	local work="$1" build="$2" deps="$3" cadical_build="$4"
	local entry name version url sha archive got src
	for entry in "${CVC5_EXPECTED_CLOSURE[@]}"; do
		IFS='|' read -r name version url sha <<< "$entry"
		[ "$name" = CaDiCaL ] && break
	done
	if [ "$name" != CaDiCaL ]; then
		echo "dep-cvc5: no CaDiCaL entry in the expected closure" >&2
		return 1
	fi
	mkdir -p "${build}/msvc-archives" "${work}/msvc-src" || return 1
	archive="${build}/msvc-archives/$(_dep_cvc5_url_archive "$url")"
	curl -fsSL "$url" -o "$archive" \
		|| { echo "dep-cvc5: CaDiCaL download failed" >&2; return 1; }
	got="$(dep_sha256 "$archive")" || return 1
	if [ "$got" != "$sha" ]; then
		echo "dep-cvc5: CaDiCaL archive hashes ${got}, expected ${sha}" >&2
		return 1
	fi
	tar -xzf - -C "${work}/msvc-src" < "$archive" \
		|| { echo "dep-cvc5: CaDiCaL extract failed" >&2; return 1; }
	src="${work}/msvc-src/cadical-${version}"
	[ -d "$src" ] || { echo "dep-cvc5: extracted tree not found: '${src}'" >&2; return 1; }
	cp "${CVC5_MSVC_DIR}/cadical.cmake" "${src}/CMakeLists.txt" || return 1
	env -u CPPFLAGS -u CXXFLAGS -u CFLAGS -u LDFLAGS -u CL \
		"$DEP_CVC5_CMAKE" -S "$src" -B "$cadical_build" -G Ninja \
		-DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_CXX_COMPILER="$DEP_CVC5_CXX" \
		-DCVC5_MSVC_DIR="$(cygpath -m "$CVC5_MSVC_DIR")" \
		-DCMAKE_INSTALL_PREFIX="$(cygpath -m "$deps")" \
		|| { echo "dep-cvc5: CaDiCaL configure failed" >&2
			_dep_cvc5_print_logs "$cadical_build" >&2; return 1; }
	env -u CPPFLAGS -u CXXFLAGS -u CFLAGS -u LDFLAGS -u CL \
		"$DEP_CVC5_CMAKE" --build "$cadical_build" -- -j "$CVC5_JOBS" \
		|| { echo "dep-cvc5: CaDiCaL build failed" >&2
			_dep_cvc5_print_logs "$cadical_build" >&2; return 1; }
	env -u CPPFLAGS -u CXXFLAGS -u CFLAGS -u LDFLAGS -u CL \
		"$DEP_CVC5_CMAKE" --install "$cadical_build" \
		|| { echo "dep-cvc5: CaDiCaL install failed" >&2; return 1; }
}

# CMAKE_PREFIX_PATH and CL carry the checkout and staging paths, so they travel
# in the environment of the configure and the build, not in the id.
_dep_cvc5_target_prebuild() {
	local work="$1" build="$2" deps="${1}/msvc-deps" short rc
	short="$(_dep_cvc5_msvc_short_dir)" \
		|| { echo "dep-cvc5: cannot create a short build folder" >&2; return 1; }
	# A subshell of its own holds the trap that removes the folder when a step
	# exits. The EXIT trap this shell shows belongs to its caller: setting it
	# here again would run the caller's cleanup, which removes the staging
	# entry, when the producer's own subshell ends.
	(
		trap "rm -rf $(printf '%q' "$short")" EXIT
		_dep_cvc5_msvc_gmp "${short}/vcpkg" "$deps" \
			&& _dep_cvc5_msvc_cadical "$work" "$build" "$deps" "${short}/cadical" \
			&& { _dep_cvc5_msvc_mask_path "$short" "$deps" \
				|| { echo "dep-cvc5: cannot mask ${short} in ${deps}" >&2; false; }; }
	)
	rc=$?
	rm -rf "$short"
	[ "$rc" -eq 0 ] || return 1
	export CMAKE_PREFIX_PATH
	CMAKE_PREFIX_PATH="$(cygpath -m "$deps")"
	# clang-cl reads extra options from CL. The compat header goes into every
	# file, because ssize_t reaches files that do not include unistd.h.
	export CL
	CL="-FI\"$(cygpath -m "${CVC5_MSVC_DIR}/compat.h")\" -I\"$(cygpath -m "${CVC5_MSVC_DIR}/include")\""
	export MSYS2_ENV_CONV_EXCL="${MSYS2_ENV_CONV_EXCL:+${MSYS2_ENV_CONV_EXCL};}CL;CMAKE_PREFIX_PATH"
	# The interpreter joins the configure here, after the id is made, so a
	# new interpreter path does not move the cvc5 id.
	local python
	python="$(cygpath -m "$DEP_PYTHON")"
	case "$python" in
		*" "*)
			echo "dep-cvc5: cvc5's configure.sh cannot pass an option with a space: '-DPython_EXECUTABLE=${python}'" >&2
			return 1
			;;
	esac
	_DEP_CVC5_TARGET_ARGS+=("-DPython_EXECUTABLE=${python}")
}

# cvc5's configure.sh takes a prefix that starts with a drive letter for a
# relative path and puts its own folder before it. The install gets a mixed path.
_dep_cvc5_target_path() {
	cygpath -m "$1"
}

_dep_cvc5_target_gmp_licenses() {
	local dir="$1" work="$2"
	mkdir -p "$dir" && cp "${work}/msvc-deps/share/licenses/gmp/"* "$dir/"
}

# The GMP DLLs go beside cvc5.dll, where configure copies every DLL from.
_dep_cvc5_target_postinstall() {
	local prefix="$1" work="$2"
	mkdir -p "${prefix}/bin" || return 1
	cp "${work}/msvc-deps/bin/"*gmp*.dll "${prefix}/bin/" \
		|| { echo "dep-cvc5: no GMP DLL under ${work}/msvc-deps/bin" >&2; return 1; }
}
