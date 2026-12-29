# AGENTS.md

This file provides guidance to AI coding agents when working with code in this repository.

`CLAUDE.md` always stays a symlink to `AGENTS.md`; `AGENTS.md` is therefore part of each session's context and is the single source of truth for agent instructions.

## Project Overview

Tau is an expressive, decidable, and executable formal software specification language. It supports satisfiability checking and program synthesis from logical specifications. The codebase is C++23, built with CMake, and targets Linux, Windows, macOS, and WebAssembly.

## Build Commands

Prefer building via `./dev preset` from the project root. It configures (fresh),
builds, and optionally tests/runs using `CMakePresets.json`. Build output goes
to `build/<build type>` (e.g. `build/debug`, `build/release`); a non-default
toolchain adds a suffix (`-gcc`, `-w64`, `-arm64`, `-msvc`), the wasm
family adds `-wasm[-nothreads|-repl-browser]`, and the generator never splits a
folder. The bv-only and no-bv packs are the one exception: they configure the
same sources with a different pack, so `{release,devel,debug}-tests-bvonly`
builds in `build/<type>-bvonly` and `{release,devel,debug}-tests-nobv` in
`build/<type>-nobv`.

```bash
./dev preset <PRESET> [run] [<CMAKE_OPTIONS>]

./dev preset devel                     # Unoptimized build, asserts live → build/devel/ (quick checks)
./dev preset devel-tests               # Unoptimized build with all tests
./dev preset release                   # Release build → build/release/      (use for full verification)
./dev preset release-tests             # Release build with all tests
./dev preset devel-tau                 # Unoptimized build of the tau CLI
./dev preset release-tau               # Release build of the tau CLI
./dev preset relwithdebinfo            # → build/relwithdebinfo/
./dev clean [all]                      # Remove stray artifacts; `all` also removes build/ and build-*
./dev regen [build-dir]                # Build the parser generation target (default build/devel)
```

Dependencies come from the local store at `~/.tau/store`. Configure resolves each one
by content id: a store hit is reused, a miss is read from the remote store named by
`TAU_STORE_REMOTE` (one private GHCR OCI artifact per entry, tagged `<dep>-<id>`), and
only then built with the preset's compiler and `TAU_BUILD_JOBS`, then published. Every
build type builds a package with the release flags, so `devel`, `debug` and `release`
share one package. An unset `TAU_STORE_REMOTE` and a failed remote read both fall
through to a build.
To build against an edited parser, edit `external/parser` and reconfigure: the
`parser-sdk` id hashes the parser tree, uncommitted edits included, so the store
builds a new parser package from it.
`TAU_STORE_KEEP` sets how many entries stay per dependency and variant, by last use
(default 2; 0 disables eviction). The variant is the manifest `target`, `compiler_id`
and `cxxflags`, so a configure for one target never evicts the package of another. Test Release publishes each package as soon as a job
has built it, when a writer pushes to `devel` or runs it by hand on `devel` or `main`, and a manual run
that names a commit publishes only one that `devel` or `main` holds (`scripts/ci/publish-guard.sh`);
every other run only reads the remote. `deps-store.yml` is a manual bootstrap: dispatched on any
branch, it builds the default branch and publishes every package (`./dev store-publish`).
The target in the id names the platform the package runs on: `linux-x86_64`
(Linux x86_64), `linux-arm64` (Linux arm64, native or cross from x86),
`windows-x86_64-mingw` (MinGW), `wasm32-emscripten`,
`darwin-arm64`/`darwin-x86_64` (AppleClang), `windows-x86_64-msvc` (clang-cl;
Boost, GMP and cvc5 from the Visual Studio clang-cl),
`windows-arm64-msvc` (Windows arm64, MSVC, native on an arm64 host). The
Windows targets build their static curl from the store; Linux and macOS use the
system curl. Spot is a host tool, never linked. Configure keeps an `ltlsynt` of
the `PATH` only when it is Spot 2.16 or later, the version the `ltl-witness`
game needs, and passes the probes of the defects that the patches `0001` to
`0004` of `scripts/dep/common/spot/patches` fix (below; the wrapper keeps clear
of the other two itself). Otherwise the store
package supplies `ltlsynt`/`autfilt`/`ltlfilt`/`ltl2tgba` and configure publishes its `bin`
as `TAU_SPOT_BIN` (the tests set it too). A package build always takes the store
package and installs the four tools and their licenses in `libexec/tau/spot`.
tau looks in `TAU_SPOT_BIN` (the `spot-bin` option), then in that folder, then
on `PATH`, so a test with stub tools names their folder as `TAU_SPOT_BIN`.
A doctest case gated on `ltlsynt_available()` decides while it registers,
before `main` binds the options, so `tests/test_helpers.h` binds `spot-bin`
from `TAU_SPOT_BIN` first; the gate probe is kept per `spot-bin` value.
The store package is Spot 2.16.3 with the patches of
`scripts/dep/common/spot/patches` applied in name order before the build. The
id records the name and the sha256 of each patch, so a changed patch gives a new
package. The package keeps the patches in `src/patches`, beside the release
tarball, and names them in `share/licenses/spot/PATCHES.md`, which a tau package
installs; `scripts/spot-source.sh` puts them in the build scripts archive of a
release. `test_spot_package` checks all of it in a build that took the store
package. A patch must not change `configure.ac` or a `Makefile.am`. Each patch
fixes one defect of Spot 2.16.3 and says which in its header: `0001` the
`to_parity()` of the default construction (a strategy that breaks its formula),
`0002` the on-the-fly synthesis of obligations, `0003` the decomposition of
`ltlsynt` (both a wrong `UNREALIZABLE`), `0004` the direct strategy under
Moore semantics (a wrong `REALIZABLE`), `0005` the global equivalence of
literals (a wrong `UNREALIZABLE`) and `0006` a decomposition that ends without
a verdict.
Each store producer has one script per target, `scripts/dep/<target>/<dep>.sh`, and
one shared recipe, `scripts/dep/common/<dep>.sh` (the parser has the same layout).
The id records the hash of both files, so a change to a target script moves the id of
that target only. `./dev dep-<dep>` (for example `./dev dep-cvc5`) runs the script of
the `-DTAU_DEP_TARGET` target, else of the host.

`windows-x86_64-msvc` builds the full pack from the store, cvc5 included.
clang-cl is the default MSVC toolchain. The `<type>-msvc` presets build with
clang-cl in `build/<type>-msvc`. tau does not build with
cl.exe: cvc5 does not compile with it (GNU named variadic macros in its
`src/base/check.h`), and an SDK links only code of its own compiler family. CI
builds MSVC with clang-cl (`release-msvc-all`) in the MSVC shell from
`ilammy/msvc-dev-cmd`; a producer's `vcvars64.bat` search is
only a local fallback. Every linked dependency builds with clang-cl: the
preset's for curl, FTXUI and the parser, and the Visual Studio clang-cl for
Boost (b2's `clang-win` toolset), cvc5, CaDiCaL (`cmake/cvc5-msvc/cadical.cmake`)
and GMP, from a pinned vcpkg whose overlay triplets
(`cmake/cvc5-msvc/triplets/`) chainload `cmake/cvc5-msvc/vcpkg-clang-cl.cmake`.
Spot alone is built by MSYS2 (UCRT64 g++, CLANGARM64 clang on arm64): tau only
runs its tools, and Spot does not build for the MSVC ABI. cvc5's configure takes
the empty toolchain file `cmake/cvc5-msvc/toolchain.cmake`, which CMake 4.5 needs
for the compile checks of cvc5's configure.
That package holds the cvc5 library only: cvc5's parser library does not link as a DLL
of its own there, and tau uses neither it nor the cvc5 binary.
The ids record these builders.
Configure copies `cvc5.dll` into the build root, where the executables are. The suites
carry no platform skip of their own: `tests/test_helpers.h` gives every
platform a scratch directory, a host-compiler probe and `tau_test_run` over
`spawn_capture`, and `tests/test_memory_query.h` reports available and current
memory per platform. A suite that needs an isolated case re-executes its own
binary as a worker and lets the parent bound it with `spawn_capture`'s
`timeout_sec`, so the same case runs on Linux, macOS, MinGW and MSVC.

Debug (`-O0`) presets (`debug`, `debug-tests`, `debug-gcc`, `debug-asan`, …)
exist but are ONLY for gdb debugging sessions — never use them for building,
verification, or test runs.

The `devel` family builds with `-O0 -DDEBUG -g0`. It compiles fast and keeps
`assert()` and every `DBG(...)` block live, but the binary runs slowly. Use it
to catch an assert, not to measure or to verify. The `release` family builds
with `-O3 -DNDEBUG`, which removes every `DBG(...)` block, so an assert never
fires there. The `debug` family adds `-ggdb3` for a gdb session.

A preset name is `<type>[-<platform>][-<content>]`. The type is `release`,
`devel`, `debug`, `relwithdebinfo` or `coverage`. The platform is the suffix
of the build folder and names the compiler: none for clang (AppleClang on
macOS), `gcc`, `arm64`, `w64`, `msvc` (clang-cl),
`msvc-arm64`, `wasm` and `wasm-nothreads`. The content is what
it builds (`tests`, `tau`, `all`, `asan`, `binding-python`, a pack, a package).
No name spells the generator: `coverage` and the `arm64`, `w64` and wasm
families use Makefiles, every other preset Ninja, and `-G` picks another.

Other presets: `{release,devel,debug,relwithdebinfo}-{tests,tau,all}`,
`{release,devel,debug,relwithdebinfo}-gcc` and `-gcc-{tests,tau,all}`, `coverage` (gcc),
`release-packages-{deb,rpm,macos}` (the package presets stay release only),
`release-packages-{deb,rpm}-gcc` (the gcc family of the Linux packages, `tau-gcc`
and `tau-sdk-gcc`, which Nightly and Release Packages build for x86_64 and arm64
beside the clang `tau` and `tau-sdk`; the name ends in `-gcc` so `./dev` packs
`build/release-gcc`), `{release,devel,debug}-w64`, `release-w64-packages`, `release-w64-packages-zip`,
`{release,devel,debug}-arm64-{tests,all}`,
`{release,devel,debug}-msvc` and `{release,devel,debug}-msvc-{tau,tests,all,binding-python}` (clang-cl),
`release-msvc-packages` (NSIS installer with the SDK box), `release-msvc-packages-zip`,
`{release,devel,debug}-msvc-arm64` and `{release,devel,debug}-msvc-arm64-{tau,tests,all,binding-python}`
(clang-cl, arm64),
`release-msvc-arm64-packages`, `release-msvc-arm64-packages-zip`,
`{release,devel,debug}-binding-python`,
`{release,devel,debug}-asan`, `all` (alias of
`release-all`), `msvc-all` (alias of `release-msvc-all`). The arm64 MSVC presets
build on an arm64 Windows host only.
Every preset has its `release-`, `devel-` and `debug-` twins — the
`-DTAU_BAS` variants and the gcc, MSVC, w64 and python families included.
A native Linux/macOS preset (clang or gcc) also has a `relwithdebinfo-` twin; the
cross, MSVC and wasm families have none. Twins build the same content (every
`TAU_BUILD_*` option and the pack) and differ in the build type only; the
MSVC presets name their pack (`_bas-msvc`), which holds the BAs of the
default pack of their target. The ctest `test_build_presets` checks both.
Every configure preset outside the package presets has a build preset of the
same name, and every test configure preset a test preset.
Default preset is `release` if omitted. macOS uses the `release`/`debug` family as-is,
where `clang`/`clang++` resolve to AppleClang. The wasm family is documented
under [WebAssembly](#webassembly) below.

Notes:
- Arguments may appear in any order: preset name, `run`, `-D…`, `-v`,
  `--target NAME[,NAME…]` (a comma-separated list of targets),
  `--keep-cache` (no `--fresh`: the cache of the build
  directory stays), `-G GENERATOR`, and `--` (args after `--` go to `tau`).
- Appending `run` runs ctest when a test preset of that name exists (every
  `*-tests` and `*-all` preset, and `coverage`), otherwise the `tau` of the
  preset's build folder. `./dev` reads the folder, the test preset and the
  toolchain of a preset from `CMakePresets.json` (`cmake/tau-preset-info.cmake`).
- Always use the explicit form `./dev preset <name>` — bare `./dev <preset-name>`
  asks an interactive Y/n question and will hang non-interactive shells.
- Legacy wrappers (`./dev debug`, `./dev release`, `./dev test-debug`, … →
  `build-Debug/`, `build-Release/`) still exist but should not be used for new work.

`tau gen` (also spelled `tau codegen`) writes an artifact folder with its own
`CMakePresets.json`. `tau compile` builds it. Without `--preset` the build is
native: it uses the SDK of the running tau (`<build>/sdk` for a build tree,
else the installed box beside the binary), the compiler that built that SDK
and a `Release` build type unless a `-DCMAKE_BUILD_TYPE` is given. A host
platform's preset (`release`, `devel`, `debug` and their `-gcc` twins) also
builds with the compiler of its SDK, since only that compiler family links
the archive and runs with it: GCC and clang mangle C++20 constrained
templates differently, and cl.exe and clang-cl return a `std::strong_ordering`
differently. `TauConfig.cmake` refuses a project compiled by another family
(gcc, clang, clang-cl and cl.exe, by `CMAKE_CXX_COMPILER_ID` and
`CMAKE_CXX_SIMULATE_ID`) and warns on another major version. When the SDK's
compiler is not at its recorded path (`tau-toolchain.txt`), the compile script
takes the same name, then the family's usual name, from `PATH`, and fails
naming `--cxx` when neither is there. `./dev compile <dir>`
builds an artifact the same way, native without `--preset` from
`build/release/sdk`. `--cxx` or `TAU_CXX` names another executable of the
SDK's compiler family, and the flag wins. `--preset` takes a platform name or any `./dev preset` name, which maps
to the platform of its build folder, and builds with that platform's SDK box
and toolchain. A **platform** is the build folder name `./dev preset`
uses: `release`, `devel`, `debug` and their `-gcc`, `-w64`, `-arm64`, `-msvc`,
`-msvc-arm64`, `-wasm` and `-wasm-nothreads` twins. Each platform has an SDK
at `build/<platform>/sdk/`, so a cross-platform artifact needs that platform
built first. `-D NAME=VALUE` and `-G <generator>` go to the emitted project
configure, and a `-D` value wins over the preset.

Key CMake options (forwarded from anywhere on the command line):
- `-DTAU_BUILD_TESTS=ON` — build unit, integration, API and REPL tests (already ON in `*-tests`/`*-all` presets). `-DTAU_BUILD_BENCHMARK=ON` adds benchmark tests separately.
- `-DTAU_BUILD_UNIT_TESTS=ON` — unit tests only
- `-DTAU_BUILD_INTEGRATION=ON` — integration tests only
- `-DTAU_BUILD_BA_TESTS=OFF` — leave out the suites the pack's algebras and backends own, which the unit and the integration tests otherwise bring (the macOS CI jobs split the suite in two shards with it)
- `-DTAU_BUILD_EXECUTABLE=ON` — build the `tau` CLI (already ON in `*-tau`/`*-all` presets)
- `-DTAU_PACK_SHARDS=N` — instantiate the pack's templates once, in N balanced translation units of libTAU, and declare them extern everywhere else (main.cpp, the test pack, the suites), instead of in `instantiate_pack.cpp` and again in every unit that uses them (`0`: off; default 8 where the list fits, else 0). A build with C++ tests has one more unit for each small pack that suites use, such as `node<bv, sbf_ba>`. 64-bit Linux with the default pack only, with gcc or in an optimized build with clang; the list is `src/pack_instances.def`, the functions of 1 KB of code and more. When a listed function is renamed or removed, or its parameters change, the build stops at its line: correct the line or delete it, since a function without a line is compiled where it is used; `scripts/mark-test-pack-owners.py <build>` deletes every such line at once, as after a merge. Regenerate the list now and then, so that new large functions are on it, with `scripts/gen-pack-instances.py <build>` from any release build whose library is built (`cmake/tau-pack-shards.cmake`; `llvm-cxxfilt` 17 or newer). The engine over the two fixture packs of `tests/fixture_packs.h` is compiled once from the same list
- `-DTAU_SPLIT_HEADERS=ON` — with clang, Python 3 and pack shards, `scripts/split-headers.py` groups eligible large templates into compilation units under `<build>/generated/split` (`cmake/tau-split.cmake`). Changing only a separated body normally rebuilds its unit. Changing a template left in a shared header can still trigger a full rebuild. The usual threshold is 400 non-whitespace characters in the body. The script excludes some frequently used classes and definitions found in more than one header. Compiler errors can name the generated file. Edit the original in `src`. GCC and suites with a node type of their own use the original headers.
- `-DTAU_TEST_PCH=OFF`, `-DTAU_PACK_PCH=OFF` — compile without the precompiled header of the C++ suites (`tests/test_pch.h`) and of the library's shards (`src/pack_pch.h`; off with gcc, which would show no warning in them). Both are cached by ccache (`cmake/tau-pch.cmake`)
- `-DTAU_BUILD_STATIC_LIBRARY=ON` — install the tau SDK (libTAU.a, headers, `TauConfig` and the `tau compile` script) under `<libdir>/tau/sdk/<platform>`. The `*-packages-*` presets set it. Outside WebAssembly it also turns `TAU_BUILD_PIC` on, so the archive links into a shared library (a C ABI for ctypes, a Python extension)
- `-DTAU_LOG_CHANNELS=ON` — enable debug/trace logging
- `-DTAU_REQUIRE_LTLSYNT=ON` — register a test that fails when `ltlsynt` cannot run, so a build without it does not pass with the LTL suites skipped. The macOS and Windows CI jobs set it, where the store package can be the only Spot
- `-DTAU_TEST_MEASURE=ON` — run every test process through `scripts/ci/measure-test.sh`, which records its wall, user and system time and its peak memory in `<build>/measure/<test>.jsonl` (needs GNU time). The doctest listener writes the time and peak memory of every case to `<build>/benchmarks/<suite>.json` in every build, and the `release-tests`/`release-all` test presets write ctest's junit to `<build>/Testing/junit.xml`; `scripts/ci/benchmark-collect.py` merges the three into one record. The Benchmarks workflow (`.github/workflows/benchmarks.yml`) does this on every push to `devel` (a push to `main` measures nothing), and by hand for any commit, branch or tag (`gh workflow run benchmarks.yml -f commit=<sha|branch|tag>`; a commit before 24b497ff gets the measuring build as `scripts/ci/measuring-backport.patch`, as far back as it applies; Test Release, Test Debug and tau-testnet take the same `commit` input), for the Linux release suite, the tau-testnet suite and the tau-overload benchmarks (`tests/benchmark/testnet/run_overload.py`: the load of growing keyed rules through the CLI, the build and first step of guarded-comparison clauses through the Python binding, a stream of seeded bitvector rules, and one rule per account through the Python binding (`tau_account_rules_repro.py`: the rules as the parts of one specification, and interpreters built and dropped in one process), one row per point with its time and peak memory; `-f suites=tau-overload` measures only these, to add a commit to that series alone), compares each record with the median of the five records of its series before the commit, a test process only with the records among them that ran the same doctest cases (`scripts/ci/benchmark-compare.py`, thresholds in `scripts/ci/benchmark-thresholds.json`), comments on the commit when a test is over a threshold, and stores the record on the `benchmarks-data` branch, ordered by commit date with one record per commit, which the dashboard at `docs/benchmarks/` (<https://idni.github.io/tau-lang/benchmarks/>) reads
- `-DTAU_LTO=OFF` — build without link time optimization (default ON where an executable or shared library is built)
- `-DTAU_BUILD_JOBS=N`, `-DTAU_HEAVY_JOBS=N`, `-DTAU_TEST_JOBS=N` — the parallel build jobs, how many of them may be heavy compiles (the depth of the Ninja pool `tau_heavy`, `0` for no pool), and the parallel tests of `./dev preset <preset> run`. `cmake/tau-jobs.cmake` computes the three from the logical cores less `TAU_HOST_RESERVE_CORES` (default 4 under WSL, whose VM holds every thread of the Windows host, else 0), the available memory (on macOS the free, speculative and inactive pages of `vm_stat`, since CMake counts the free pages only there) less a tenth, at least 2 GiB, and the compiler. The peak memory of J build jobs, H of them heavy, is the lower of `H × TAU_HEAVY_JOB_MEMORY_MB + (J − H) × TAU_LIGHT_JOB_MEMORY_MB` (every job at its worst: 7500/2500 MiB with gcc, 2800/1500 with clang) and, for clang only, `TAU_BUILD_PEAK_BASE_MB + J × TAU_BUILD_PEAK_JOB_MB` (12000 + 750 J for clang by default, available for gcc when both variables are set). The second estimate applies up to `TAU_BUILD_PEAK_MAX_JOBS` (32 by default), and it does not depend on the heavy jobs, so where it is the lower bound the heavy jobs are half the build jobs. The build jobs are the most that fit with a quarter of them heavy, the heavy jobs the most that fit beside them up to half, and the tests as many as fit at `TAU_TEST_JOB_MEMORY_MB` (1000) each, up to the cores left. The compiler is `CMAKE_CXX_COMPILER_ID` at configure; in script mode it is the compiler of the configure preset `TAU_JOBS_PRESET` (its own or a parent's `CMAKE_CXX_COMPILER` or toolchain file; `./dev preset` passes its preset), else the basename of `$CXX`; anything not clang takes gcc's figures; `TAU_JOBS_COMPILER=gcc|clang` overrides it. A `-D` or the environment variable of the same name keeps its value and the others are computed around it; `-DTAU_BUILD_JOBS=0` computes the build jobs and ignores the environment. A configure without `./dev` takes the same counts, and hands the build jobs to the store producers. `TAU_JOBS_CORES` and `TAU_BUILD_MEMORY_MB` replace the detected cores and memory (to compute another machine's values), and `TAU_JOBS_MAX` caps the build and test jobs on a shared machine. `./dev preset` prints the three numbers (`Jobs: build …, heavy …, test …`), and so does the configure. The heavy targets include libTAU, the `tau` CLI (its LTO link too), the `TAU_test_pack` shards and the suites of `TAU_HEAVY_TESTS` in `tests/CMakeLists.txt` (`cmake/tau-heavy-pool.cmake`). The target `tau_heavy_targets` builds them all, for a machine where nothing fits beside one of them: `--target tau_heavy_targets -DTAU_BUILD_JOBS=1` first, then the rest with `--keep-cache` (the macOS arm64 job)
- `-DTAU_PYTHON_VERSION=<ver>` — Python version the nanobind binding builds against (default `3.14`, matched `EXACT`; `3.15` also builds, with a 3.15 interpreter from `./dev dep-python-venv -DTAU_PYTHON_VERSION=3.15`). Test Release runs the binding tests under 3.14 in the suite and again under 3.15 on the same tree (`scripts/ci/binding-python-pass.sh`, the Docker `TAU_PYTHON_EXTRA` build argument on Linux); Nightly and Release Packages build a wheel for each of 3.14 and 3.15 (the Docker `tau-wheel` stage takes `TAU_PYTHON_VERSION`)
- `TAU_PYTHON=<path>` — interpreter for the binding. The interpreter must be that version and carry nanobind. `./dev dep-python-venv` builds one (e.g. `$HOME/.tau/py314/bin/python3`) and hands it to a CI job through `$GITHUB_ENV`. Without `TAU_PYTHON`, `./dev preset` hands the configure that venv, else `python<version>` on `PATH` (`dep_python` in `scripts/env`)
- WebAssembly-only options are listed under [WebAssembly](#webassembly).

Hashing is done in `uint64_t` regardless of the platform's `size_t` width
(`external/parser/src/utility/hashing.h`), so the mixing is identical on
32-bit targets (wasm32) and 64-bit ones. A string (a name, a type, the text
of a constant) goes through `tau_string_hash` (`src/tau_string_hash.h`). It uses
the public-domain MurmurHash64A of the parser, which gives the 64-bit libstdc++
`std::hash` values. `-DTAU_USE_PORTABLE_HASH=OFF` uses `std::hash` instead, for
benchmarks. Do not use `std::hash<std::string>` for a hash that can give an
order: libstdc++, libc++ and MSVC give different values. Hash order is
observable in printed output. `tests/unit/test_hash_order.cpp` pins tree hashes
and printed orders, so a platform that orders differently fails there.
Never walk a `std::set<tref>`, a `std::map<tref, …>` or an unordered container
where the order can be seen, and take no name or number from a counter of the
process. See `docs/design/same_answer.md`. The `test_walk_order` check
(`scripts/check-walk-order.py`) compares recognized patterns with the reviewed
list in `tests/lint/walk_order.txt`. It can miss indirect walks. Other tests
compare with `matches_wff_mod_and_or` / `matches_bf_mod_and_or`
(`tests/test_helpers.h`) rather than pinning a spelling. They compare trees up
to the order and the grouping of the operands of one and/or connective; the
types of the nodes and the directions of the streams count, so an expected
formula spells every type that is not the default one.

## Running Tests

```bash
./dev preset devel-tests               # Quick check: build tests in build/devel/ (run single tests while iterating)
./dev preset release-tests run         # Full verification: build + run all tests in build/release/

# Run tests matching a pattern (test presets work from the project root)
ctest --preset devel-tests -R <pattern> --output-on-failure
ctest --preset release-tests -R <pattern> --output-on-failure

# Build what one test runs in build/devel (devel-tests: its suite, or tau for a
# REPL case) and run it under ctest; ./dev gdb does the same in debug-tests
./dev test <TEST_NAME>

# Run a single compiled devel test binary directly
./build/devel/test_bool
./build/devel/test_integration-interpreter

# Run a single compiled release test binary directly (test binaries sit at the
# root of the build tree, not under tests/)
./build/release/test_bool
./build/release/test_integration-interpreter
```

Expected answers of a new feature come from an oracle that shares no code with
it. Five exist: `tests/second_order_oracle/` (functions, by enumeration),
`tests/operators_oracle/` (operators, by enumeration and sets of types),
`tests/temporal_oracle/` (an explicit game solver), `tests/numeric_oracle/`
(exact arithmetic) and `tests/string_oracle/` (equality, by enumeration). Each
writes a family of `test_repl-*_independent_*.cmake` files; change the
generator, not the files.

A repair is finished only with a test that fails without it. A fault that can be
typed goes as a question into `tests/repl/regressions/<topic>.txt`, under a name
that says what went wrong and a comment that says why the answer is right; a case
in the suite of the feature does as well. The right answer comes from the README
or from the meaning, never from what Tau prints. A fault that is found and not
cured yet goes there at once, marked `open`: its case
`test_repl-regression-<name>` passes while the answer is wrong and fails on the
day it is right, and the cure takes the mark out.
`cmake -DTAU=<tau> -P tests/repl/check_regressions.cmake` asks all questions of
any program, without a build, and says how many it gets right.

Tests use the **doctest** framework; the configure step downloads its header to `src/doctest.h`. Test organization uses `TEST_SUITE` / `TEST_CASE` macros. Test helper headers live in `tests/` and its subfolders (e.g., `test_helpers.h`, `test_tau_helpers.h`, `integration/satisfiability/test_integration-satisfiability_helper.h`).

A suite does not compile the engine again for the pack's node: `src/extern_template_test_pack.h`, included by force, declares what libTAU and the library `TAU_test_pack` already hold. `src/test_pack_instances.def` is the long list of it, generated from a Linux build and read on 64-bit Linux alone; `src/test_pack_entries.def` is the short one of every other platform, written by hand. When a suite takes much longer to compile there than on Linux, it calls an entry point that the short list lacks. `scripts/check-pack-lists.py` checks both.

`tests/CMakeLists.txt` keeps a `TAU_SKIP_TESTS` cache list of C++ suites that are not built by default because REPL tests cover the same ground; pass `-DTAU_SKIP_TESTS=` (empty) to build and run them too.

A `Debug` build multiplies every ctest `TIMEOUT` by `TAU_TEST_TIME_SCALE` (default 10 there, 1 elsewhere) (`cmake/tau-test-time-scale.cmake`). No REPL case runs under a time or memory limit unless it sets one (`TAU_TIME_LIMIT`, `--time-limit`, `set time-limit`, and the same for `memory-limit`).

`TAU_SLOW_TESTS` in the same file lists the tests that take minutes each. ctest starts them first, and `-DTAU_TEST_SKIP_SLOW=ON` leaves them out: their C++ suites are not built and their other entries register disabled.

A slow C++ suite can run as several tests, `<suite>-1` … `<suite>-k`, each on one range of its doctest cases: `TAU_TEST_SHARDS_<suite>` in the same file lists the ranges (`1-4 5-5 6-`), contiguous from 1 with the last one open, and configure refuses any other list. Where the numbers of the slow cases are not the same in every build, `TAU_TEST_OWN_CASES_<suite>` lists their names instead: each runs in a test of its own, and `<suite>-1` runs the other cases. A shard is slow when its suite is in `TAU_SLOW_TESTS`.

A test that builds an emitted artifact (the `compile_verb`, `compile_types`, `ba_compile` and `codegen_cli` compile cases, and `gen_verb`) counts as several of ctest's `-j` slots (`PROCESSORS`, `tau_test_mark_compile` in `tests/CMakeLists.txt`). Configure sizes the weight so that `-j TAU_TEST_JOBS` runs as many of them at once as the cores the jobs may use (the logical cores less `TAU_HOST_RESERVE_CORES`, at most `TAU_JOBS_MAX`) and the memory hold (`TAU_COMPILE_TEST_CORES`, `TAU_COMPILE_TEST_MEMORY_MB`, `cmake/tau-jobs.cmake`): 4 cores and 3700 MiB each with gcc, 1 core and 1700 MiB with clang, whose link runs on one, but never more than half of `TAU_TEST_JOBS`, so the other tests keep the remaining slots. A machine with room for only one runs them one at a time.

CI (`.github/workflows/test-release.yml`) scales each run to its trigger. Only a push to `devel` and the nightly run start it by themselves; a push to any other branch (`feature/**`, `issue/**`, …) starts no workflow, and such a branch runs it by hand. A push to `devel`, a manual run on `devel` or `main` and the nightly run of `devel` build every platform and pack; a manual run on any other branch builds the branch tier: Linux x86_64 with the default pack (no ASan and no out-of-tree BA job), macOS arm64 and Windows x86_64. The `tier` input of a manual run asks for `full` or `branch` on any branch, and `auto`, its default, picks by the branch. The nightly run tests the head of `devel` only when no Test Release run has tested it, push or manual (`scripts/ci/test-release-tier.sh`): only a finished run counts, and a cancelled one does not. Every run runs the slow tests too, and no workflow runs on a pull request. Dependabot (`.github/dependabot.yml`) proposes the updates of the actions, which the workflows pin to a commit, once a month in one pull request against `devel`; each such pull request needs a manual Test Release run of its branch with `tier` set to `full`, since the actions run on every platform. A newer run of the same branch, commit or nightly cancels the test jobs of the older run, while the jobs that build and publish store packages (the environment jobs, gcc and the WebAssembly node job) wait for the older run's, so no package build is cut short. The compiler caches live in the registry of `TAU_STORE_REMOTE`, one tag per job (`scripts/ci/ccache-remote.sh`): every run reads them, and a writer's push or manual run on `devel` or `main` and the nightly run write them. A job writes its cache only after its restore finished, and neither the pull nor the push carries ccache's `tmp/` and `lock/` (the state of one machine, its inode cache among it) or an empty file. The LTL sweep (`ltl-sweep.yml`) runs nightly on `devel` and by hand. Nightly Packages (`nightly-packages.yml`) packages the head of `devel` each night until a run has published it (the scheduled run starts on `main`, the default branch, and starts again as a manual run of `devel`; a manual run packages the head of its own branch), as a draft release that only the writers of the repository see, and deletes the `nightly-*` drafts older than 14 days, with their tag if they have one (`scripts/ci/prune-nightlies.sh`). Test Debug (`test-debug.yml`, by hand only) calls the same workflow with `build_type: debug`: every job of the full tier with its debug preset (the `devel` and the out-of-tree BA jobs as they are, gcc with `debug-gcc`, ASan with `debug-asan-tests`), and compiler caches tagged `ccache-<job>-debug`. Every run is named `<workflow>: <commit message>`. A push run takes the whole message from its event (an expression cannot cut it at the first line). A manual or scheduled run is named `<workflow>: <first line>` (` on <sha>` when the commit is not the head of the branch) by `scripts/ci/name-run.sh`: a run without a `title` input starts itself again with one and cancels itself, and the titled run deletes it. A workflow that starts another passes the title itself (`name-run.sh dispatch`).

Always follow those guidelines using `./dev` and `ctest` to run tests.
Workflow: `devel` is only for a quick build check and for iterating during
development (single tests). When the work is finished, run the FULL test
suite once in `release` before committing — do not run the full suite in
devel first. Never use debug (`-O0`) builds or test runs for verification;
debug exists only for gdb.

## Logging and diagnostics

`src/logging.h` is the reference for logging. It documents the stream macros
(`LOG_ERROR`, `LOG_WARNING`, `LOG_INFO`, `LOG_DEBUG`, `LOG_TRACE`), the color
helpers, and the line-number helpers. Error, warning and info messages always
print. A debug or trace message needs two gates open at the same time:

- `-DTAU_LOG_CHANNELS=ON` compiles the debug and trace channels in. A
  `DEBUG` build (devel, debug) compiles them in without it.
- The channel name must appear uncommented in the `LOG_ENABLED_CHANNELS` list
  in `src/logging.h`. Each file names its own channel with `LOG_CHANNEL_NAME`,
  usually after the includes. Most channels in that list stay commented out.

A test binary needs a third option, `-DTAU_LOG_TRACE_TESTS=ON`. It makes the
test main lower the severity to trace (`tests/test_main.cpp`). Without it the
severity stays at info, and no trace line prints even with the channel on.

Each level has one job:

- **Trace** prints the inputs of a function at its entry and its output right
  before it returns, one value per line, in the form
  `LOG_TRACE << "solve_minterm_system/system: " << LOG_VAL(system);` —
  the function name, the variable name (`result` for an unnamed return
  value), then the value and nothing else. Nothing is traced in the middle of
  a function or inside a loop.
- **Debug** narrates the algorithm: a sentence-case message, then the value,
  as in `LOG_DEBUG << "Fm to check sat: " << LOG_FM(fm);`. A reader of the
  debug lines of a channel alone must be able to follow each step and each
  decision. Write one line per step. Never log per node, per atom or per bit.
- **Info** is user-facing output only.

A line that carries a message is a debug line, never a trace line. Print a
formula with `LOG_FM`, and any other value (a collection, a substitution, an
optional, a bool) with `LOG_VAL`. Both print `null` for an empty tree, and
a formula that unfolds to more than `log-max-nodes` nodes (default 10000)
prints as its size. Do not dump whole trees. Do not wrap a log
in `DBG(...)` or `#ifdef DEBUG`: a filtered-out line costs one branch. The
only wrappers are `HOOK_LOGGING(...)`, for the hooks that run on every node
creation, and the parser's `DEBUG_TREE_REWRITER`, for the rewriter that runs
on every rewritten node (channel `tree_rewriter`; the switch is in
`src/logging.h`). Every file that logs defines its own `LOG_CHANNEL_NAME`, and
every channel appears in the `LOG_ENABLED_CHANNELS` list (the test
`test_log_channels` checks it).

`src/tau_diagnostics.h` gives the other instrument, over
`external/parser/src/utility/diagnostics.h`. A `report` collects structured
nodes instead of text. `report::open(name)` opens a timed scope and records the
elapsed microseconds when the scope closes. The same report carries counters
(`info_count`) and memory figures (`info_kb`), and the scope names show which
branch a run took. Set `rule_counting` to get per-rule hit counts. Prefer a
report over a trace channel when you must measure, count, or benchmark.

## WebAssembly

Tau builds for wasm through Emscripten as four separate artifacts: a
**library** (`tau.js`/`tau.wasm`, an embind wrapper over `src/api.h`),
**the test suite**, **the CLI** (`tau_repl.js`, the REPL suite runs it
under node), and **the browser REPL** (`tau_repl_web.js`, FTXUI over
xterm.js).

Each pack builds in one directory, named after the preset. The release family's
base folder is `build/release-wasm`, shared by `release-wasm`,
`release-wasm-all-tests`, `release-wasm-all-tests-browser`, `release-wasm-repl`
and `release-wasm-repl-tests`; the no-threads pack uses
`build/release-wasm-nothreads`, and the browser REPL keeps its own
`build/release-wasm-repl-browser` because its link settings conflict with the
others — see the constraints below. Every preset exists as `release-wasm-*`,
`devel-wasm-*` and `debug-wasm-*`, in `build/release-wasm*`,
`build/devel-wasm*` and `build/debug-wasm*`, with the native devel/debug
families' own build-type settings. The no-thread pack is `<type>-wasm-nothreads`
(`release-wasm-nothreads`, `devel-wasm-nothreads`, `debug-wasm-nothreads`, and
their `-all-tests` variants) in `build/<type>-wasm-nothreads`.

| preset | builds | runs |
|---|---|---|
| `release-wasm` | the library | nothing |
| `release-wasm-all-tests` | the library, the C++ suite and the CLI | the C++ suite, the REPL suite and the js parity check, under node |
| `release-wasm-all-tests-browser` | the above, plus Chrome | the compiled suite in headless Chrome |
| `release-wasm-repl` | the CLI | nothing |
| `release-wasm-repl-tests` | the CLI | the REPL suite under node |
| `release-wasm-repl-browser` | the browser REPL page | nothing |
| `release-wasm-repl-tests-browser` | the browser REPL page | the REPL suite inside it, in headless Chrome |
| `release-wasm-nothreads`, `release-wasm-nothreads-all-tests`, `release-wasm-nothreads-all-tests-browser` | as above, without `-pthread` | as above |

The two `*-browser` suite presets reconfigure the node folder with
`TAU_BUILD_BROWSER_TESTS=ON`, so the compiled suite is not built twice.
`release-wasm-repl-tests-browser` replays the node build's ctest REPL cases in
`build/release-wasm-repl-browser` (`TAU_REPL_BROWSER_TEST_LIST_DIR`), so configure the
node build (`release-wasm-repl-tests`) first.

```bash
./dev dep-emsdk.sh                                       # emsdk → $TAU_SHARED_PREFIX/emsdk

./dev preset release-wasm                                # tau.js + tau.wasm + tau.esm.mjs
node build/release-wasm/tau.node.js                      # smoke test
node bindings/js/tests/parity.js                         # wasm vs native

./dev preset release-wasm-all-tests run                  # C++ suite, REPL suite and parity, under node
ctest --test-dir build/release-wasm -R test_repl -j 8    # the REPL cases alone
./dev preset release-wasm-all-tests-browser run          # the compiled suite in headless Chrome

./dev preset release-wasm-nothreads                      # tau.js, no SharedArrayBuffer (see below)
./dev preset release-wasm-nothreads-all-tests run        # suite and CLI, no threads

./dev preset release-wasm-repl-tests run                 # tau's own REPL suite, run under node

./dev preset release-wasm-repl-browser                   # tau_repl_web.js (needs pthreads)
./dev preset release-wasm-repl-tests-browser run         # the REPL suite inside the browser REPL
./dev tau-repl-serve [port] [build-dir]                  # serve the REPL page

./dev preset release-wasm --target tau_js_publish        # publish the npm package to the store
```

Options:
- `-DTAU_BUILD_EMSCRIPTEN=ON` — selects the toolchain; set by the presets. It gates
  `include(use-emscripten)` before `project()`, which is why no preset names a
  `toolchainFile` (a preset-supplied one never loads at that point).
- `-DTAU_BUILD_BINDING_JS=ON` — the embind library, mirroring `TAU_BUILD_BINDING_PYTHON_NANOBIND`.
- `-DTAU_BUILD_BROWSER_TESTS=ON` — runs the compiled wasm suite in headless Chrome as the
  `browser_suite` ctest entry. Configure installs Chrome and `puppeteer-core` itself
  via `dep-chrome.sh`/`dep-js-test-deps.sh`. Emscripten-only; fatal otherwise.
- `-DTAU_BUILD_REPL_BROWSER_TESTS=ON` — replays the REPL suite inside the browser REPL
  page as the `repl_browser_suite` ctest entry; requires `TAU_BUILD_REPL_WASM=ON`, whose
  page it drives, and reads its case list from the node build of the same build type
  (`TAU_REPL_BROWSER_TEST_LIST_DIR`, set per family by the `*-wasm-repl-tests-browser`
  presets, default `build/release-wasm`). Installs Chrome and `puppeteer-core` the same
  way. Emscripten-only; fatal otherwise.
- `-DTAU_PARITY_REQUIRE_NATIVE=ON` — make a missing or out-of-date native tau a fatal
  configure error instead of dropping the `js_parity` test. The `*-wasm-all-tests`
  presets and the `wasm-node` Docker stage set it. Emscripten-only.
- `-DTAU_BUILD_REPL_WASM=ON` — `tau_repl_web.js`. Emscripten-only; fatal otherwise.
- `-DTAU_WASM_PTHREADS=OFF` — drops `-pthread` (the `release-wasm-nothreads`
  preset). Default ON. Emscripten-only; fatal otherwise.
- `-DTAU_WASM_REPL_MODEL=sleep|pthreads` selects how the FTXUI REPL waits
  for input. The default, `sleep`, links JSPI into every executable that
  compiles the FTXUI REPL. `pthreads` is not implemented yet. The option is
  Emscripten-only. A non-default value is fatal on a native build.

Four constraints, each of which has broken a build here:
- **A BA manifest names the store targets it does not support.** A wasm
  configure drops `bv`, `hsb` and `nlang` from the default pack and prints a
  reason for each; an explicit `TAU_BAS` naming one of them is fatal. This pack
  exercises a capability fold's empty case.
- **`-pthread` is the default for every wasm target.** Threads are distributable and
  used widely. `-DTAU_WASM_PTHREADS=OFF` (the `release-wasm-nothreads` preset) keeps
  the droppable configuration: it drops `SharedArrayBuffer`, so the embedding page
  needs no COOP/COEP. In FTXUI, `ScreenInteractive::Install()` spawns threads with
  no single-threaded fallback, so the REPL always needs `-pthread` and `-sJSPI`, for
  the `emscripten_sleep()` call in the FTXUI input loop.
- **Every linked object must agree on the exception encoding.** Tau builds with
  `-fwasm-exceptions -sWASM_LEGACY_EXCEPTIONS=0`; a Boost package built the other
  way fails `wasm-ld` with undefined `__cpp_exception`. The encoding travels in the
  store id's `cxxflags`, so a flag change selects a different Boost package.
- **Values that must agree across platforms need a fixed width.** wasm32 is the only
  32-bit target here, and `size_t` is a word size, not a width. `tau_tree.h`'s node
  word and `bintree::hash` are `uint64_t` for this reason; do not "simplify" them.
  Node data is still read back as `size_t`, so a numeric literal must fit both
  the node word and `size_t` (`tau_tree_from_parser.tmpl.h`).

The suite is the non-REPL tests whose algebras the wasm pack holds. The REPL tests
run for wasm only through a preset that turns `TAU_BUILD_REPL_TESTS`
on (`release-wasm-all-tests`, `release-wasm-repl-tests`,
`release-wasm-nothreads-all-tests`), which builds the wasm CLI in
`build/release-wasm`; every other wasm preset skips them, so their compiled suites
still defer to them instead. `release-wasm-repl-tests-browser` replays those same
cases in the browser REPL page.

The wasm library is also the npm package: configure writes `package.json` into the
build directory and `tau_js_package_assets` (bindings/js/CMakeLists.txt) copies the
`LICENSE.md` and the test scripts its `files` list names, so the build directory is
the installable package. `tau_js_package_licenses` fills its `licenses/` folder
with the licenses of the parser, Boost, unordered_dense, Emscripten and musl.
`tau_js_publish` runs the `dep-tau-js` producer, which puts exactly those listed
files and the `licenses/` folder into the local store like every other package.
There is no npm registry and no npm token anywhere in the build or CI, and
`"private": true` makes `npm publish` refuse the package. The package
is the library only, never the REPL; its threading follows the preset, so
`release-wasm-nothreads` yields a library without `-pthread`.

CI splits the wasm gate in two: the `wasm-node` Docker target builds the library,
the pthread suite under emsdk's node and the parity check, and `wasm-browser`
builds the browser REPL page, runs the compiled suite in headless Chrome and
checks the page starts. Both derive from the `wasm-deps` image, which installs
only emsdk; Boost, FTXUI, unordered_dense and the parser SDK resolve from the
store at configure time, with the pthread variant in the id. The `wasm-node`
target also runs the `release-wasm-nothreads` suite unless the build argument
`TAU_WASM_NOTHREADS_TESTS=no` turns it off, as CI does.

## Architecture

### Where the reasons are

[`docs/design/`](docs/design/README.md) has a page for each of the larger parts:
what it does, how it is put together, what else was considered, what must stay
true. **Read the page of a part before you change it, and update the page in the
same commit.**

| part | page | code |
|---|---|---|
| how `sat`, `realizable` and `run` decide | [`temporal_decisions.md`](docs/design/temporal_decisions.md) | `src/satisfiability.*`, `src/ltl_aba*`, `src/backends/spot` |
| the direct fixpoint route | [`fixpoint_route.md`](docs/design/fixpoint_route.md) | `src/fixpoint_*` |
| the start at step 0 | [`time.md`](docs/design/time.md) | `src/tau_tree_extractors.tmpl.h`, `src/early_time.*` |
| type `tau`, sets of programs | [`tau_algebra.md`](docs/design/tau_algebra.md) | `src/boolean_algebras/tau`, `src/program_set.*` |
| revision of a running specification | [`revision.md`](docs/design/revision.md) | `src/interpreter.*`, `src/pointwise_revision.h` |
| quantifiers over Boolean functions | [`function_quantifiers.md`](docs/design/function_quantifiers.md) | `src/second_order` |
| operators between Boolean algebras | [`operators.md`](docs/design/operators.md) | `src/second_order` |
| `int[n]`, `float[e,p]`, overflow | [`numbers.md`](docs/design/numbers.md) | `src/boolean_algebras/bv`, `src/floating_point` |
| the type `str`, equality only | [`strings.md`](docs/design/strings.md) | `src/boolean_algebras/str` |
| generated programs | [`generated_programs.md`](docs/design/generated_programs.md) | `src/program_main.*`, `src/tau_compile.*`, `src/cpp_codegen.*` |
| the engine inside another program | [`library.md`](docs/design/library.md) | `src/api.h`, `bindings/` |
| the same answer in every run | [`same_answer.md`](docs/design/same_answer.md) | `src/tau_tree.h`, `src/tau_tree_builders.*`, `scripts/check-walk-order.py` |
| errors, warnings, hints | [`messages.md`](docs/design/messages.md) | `src/tau_diagnostics.h`, `src/parse_error_hint.h`, `src/typed_line_note.h` |
| quantifier elimination | [`anti_prenex.md`](anti_prenex.md) | `src/anti_prenex` |
| one loop over the rules for quantifiers | [`decision_loop.md`](docs/design/decision_loop.md) | `src/decision_loop.*` |

### Boolean Algebras (`src/boolean_algebras/`)

The core abstraction. Every BA is a plugin in its own directory:
- `sbf/` — simple Boolean formulas (BDD-backed)
- `tau/` — Tau BA (embedding Tau specs as a BA)
- `qint/` — rational intervals · `qlt/` — dense linear order (non-aba omcat)
- `str/` — strings of bytes compared for equality only (non-aba omcat, no order)
- `hsb/` — half-open polyhedra in R^d · `nlang/` — natural-language BA
- `bv/` — bitvectors (CVC5 and/or bitblasting); the only *parameterized* types
  (`bv[8]` and `bv[16]` are distinct types of one family). It owns three
  families over the same bits: `bv[n]` unsigned, `int[n]` signed and
  `float[e,p]`, IEEE 754 (`src/floating_point/` has the operations). The
  engines read `bv[n]` only: the operators of the other two are written over it
  when a node is built (`bv/heuristics/bv_lowering.h`, `float_lowering.h`)
- `bool_ba.h` + `bool_descriptor.tmpl.h` — classical Boolean algebra; described
  like the rest but not a `TAU_BAS` entry, since packs such as
  `node<bv, Bool>` still need it
- `nso_ba.h` — the operators `&`, `|`, `~`, `^` and the zero tests on trees
  (`tree<node<BAs...>>`), so that the solver can treat them as elements

What remains flat in `src/boolean_algebras/` is not a BA plugin: the descriptor
interface (`ba_descriptor.h`, `ba_pack_traits.h`), `bool_ba.h` and its
descriptor, and the `nso_ba` / `variant_ba` / `product_ba` combinators. Include
a BA as `boolean_algebras/<id>/<id>[_ba].h` — the flat `<id>.h` paths are gone.

#### The Tau BA is one Boolean algebra, under the semantic operations

A `{ spec }:tau` value stands for the set of programs that realize `spec`. Its
zero is "unrealizable", and the Boolean algebra is the one of these sets:
between tau values, `|` is `|||` (union of program sets), `&` is `&&&`, and
`'` is the semantic complement `-` (the programs that do not realize the
spec, which is not `{ !spec }`). So `x = 1` means every program realizes `x`
(the spec is valid), and `x = y` means `x` and `y` are realized by exactly
the same programs. The formula connectives `&&`, `||`, `!` and the temporal
operators remain, but only inside a specification (and inside a constant's
braces): `{A} | {B}` is `{A ||| B}`, a different element from `{A || B}`.
Streams named inside a constant's braces are the same streams as
everywhere else: `u[t] = { always o2[t] = 0 }:tau` constrains the o2 of the
specification it revises, and two constants that name o1 speak of one o1.
Never rename or separate a constant's streams; only the engine's own hidden
streams must be fresh with respect to everything they are combined with.
Program-set brackets `{{ ... }}` are not part of the language; they are a
syntax error.

`{ }:tau` constants that read before step 0 are compared for every past, a past being
the values of the streams, inputs included, before step 0, one past for all the
constants of a question.
For values carried to `u`, the tests for 0 and 1 range over nonempty
histories. Revision uses the actual history. See
[Pointwise revision details](README.md#pointwise-revision-details)
and [revision.md](docs/design/revision.md) for the two clocks.

Tau values with the formula operations and the realizability zero do NOT form
a Boolean algebra. `{always i1[t]:bv[1] = 0}` and `{sometimes i1[t]:bv[1] != 0}`
are each unrealizable, so each is 0, yet their formula disjunction holds on
every trace and is realizable. Any Boolean-algebra law applied to tau values
through formula operations can therefore give a wrong answer. Code that
handles tau values must be reviewed for these mistakes:
- tau values combined or simplified with `&&`, `||` or `!` of their formulas
  where the algebra's `&`, `|` or `'` is meant (normalizer, solver,
  quantifier elimination, recurrence fixpoints, hooks);
- `x = 1` or `x = y` decided by realizability of the formula complement or of
  the formula xor;
- a tau value replaced by `T`, `F` or another value because a test said they
  are equal (run values, revision updates, recurrence fixpoints, the data
  game's coding of stream values): keep the value as written, and decide
  "same element" by identity;
- reasoning that treats an atomless algebra (`tau`, `sbf`, `qint`, `hsb`) as
  the two-element one: such an algebra has elements strictly between 0 and 1,
  and every nonzero element has a nonzero part strictly below it.

`tests/repl/commands/test_repl-atomless.cmake` guards the atomless property.
Tests for the tau algebra's laws belong next to any change to the operations
above.

### Backends (`src/backends/`)

What algebras stand on, and no algebra itself — no manifest, no descriptor, no
`TAU_BAS` id:
- `bdds/` — the BDD library sbf is built on, plus `var_dict`, its variable
  symbol table; core's `tau_bdd.h` uses it directly, so it is in `tau.h`.
  `data_bdd.h` is the table of the data game and the direct fixpoint route
- `cvc5/` — the CVC5 wrapper bv and hsb share; deliberately **out** of `tau.h`,
  so an out-of-tree BA needs no CVC5 headers to include it
- `spot/` — the Spot wrapper for `ltlsynt`, `autfilt`, `ltlfilt` and `ltl2tgba`. LTL
  synthesis runs these tools as processes, so this backend links no library

A backend is compiled and linked only when a pack member asks for it, through
that BA's `TAU_BA_REQUIRES_PACKAGES` / `TAU_BA_LINK_LIBS`.

A backend serves an engine as well as an algebra: no algebra asks for the Spot
backend, the LTL pipeline of core does.

The BAs of a build are its **pack**, chosen at configure time with
`-DTAU_BAS=` (default: every in-tree BA, `sbf,tau,qint,qlt,nlang,bv,hsb,str`
today in the order of `TAU_BAS_DEFAULT_ORDER`, minus the BAs a manifest does
not support on the store target). `cmake/tau_bas.cmake`
globs `src/boolean_algebras/*/ba.cmake` manifests and generates `tau_pack.h`
into the build tree, providing `tau_pack::node_t`, `TAU_PACK_BASE_BAS` and
`TAU_PACK_FULL_BAS` — use those instead of spelling a pack literally.

Which type names that pack owns is answered by `node::ba::types()` (owning
strings), `type_names()` and `types_joined()` (both `constexpr`, from the
descriptors' `type_name`). Core validates a spec's annotations against them
through `pack_owns_ba_type[_name]` in `ba_types.h`, matching by family name so
`bv[8]` needs `bv` in the pack; the type ids core reserves for itself
(`tau_type_id`, `nat_type_id`, `untyped_type_id`) are exempt, and no BA is
named to do it.

A BA reaches core only through `ba_descriptor<BA, node>` (`ba_descriptor.h`);
`ba_descriptor_complete` lists the mandatory members. **There are no
hand-written per-pack dispatchers left** — one generic descriptor-driven
`base_ba_dispatcher` serves every pack, default or reduced.

Beyond the mandatory surface, a BA may declare **optional capabilities**, which
core probes by named concept (`ba_has_<capability>` in `ba_descriptor.h`) and
never by BA name. The full table, each member with its resolution rule, is in
`docs/adding_base_bas.md`. The folds live in `ba_pack_traits.h` as `pack_*`
(`literal_incomplete` included, as `pack_literal_incomplete`), with two
exceptions: `print_constant` and `hash_constant` are read at the point of use,
since a variant visit already names the one BA to ask; and the folds
needing solver types sit beside their consumer:
`omcat_solve_inequality_system` in `solver.tmpl.h` and the comparison hooks in
`hooks_wff.tmpl.h`. The carrier pair feeds
`pack_bool_carrier_type`, the type core builds a plain 0/1 in (an LTL state bit): `can_host_bool` marks a candidate (bv, sbf, Bool),
`bool_carrier_type` names *which* of its types when that is not `type_tree()`
(bv answers `bv[1]`), and the winner is resolved per pack from the
`-DTAU_BOOL_CARRIERS=bv,sbf,bool` preference order. A decision narrows it to
the candidates whose types its formula holds (`formula_bool_carrier_type`,
`bool_carrier_scope` at the entry of `is_tau_formula_sat`,
`is_ltl_aba_realizable`, `compile_program_set`, `make_interpreter`,
`build_program_desc` and `make_table_provider`), so a formula over sbf alone
gets its hidden bits in sbf and never brings up the bitvector solver; core
builds a hidden 0/1 stream with `bool_carrier_type`, which reads the
innermost live scope, and `pack_bool_carrier_type` only where no decision is
in progress (the literal fallback of the dispatcher, the bit machine's
type). The same carrier renders a
type no BA owns, asked about its own type — do not add a second capability for
that, `bv[1]`'s literals already are `1`/`0`. `print_constant` is how a BA whose
own `operator<<` formats a constant unhelpfully (bv prints SMT-LIB) says how Tau
should render it. Each fold's empty case is chosen deliberately —
`pack_bool_carrier_type` static_asserts (reaching it means a gate drifted),
while `pack_solve`, `pack_zero_constant` and `pack_type_has_arith_ops` return
nullopt/nullptr/false because "no BA owns this type" is ordinary. When writing a fold, name the capability as a concept in
`ba_descriptor.h` and test the name with `if constexpr` inside
`pack_visit_all` or `pack_owner_apply`; never nest a `requires`-expression
inside the fold's lambda (gcc 13 crashes on it), never use `?:` in a fold
expression (it instantiates both arms for every BA), and never call a lambda
expression inside the fold pattern (clang 17 and 19 crash on it). The ctest
`test_fold_shapes` rejects all three.
`default_type_priority`: lower wins the pack's default type; tau 0, sbf and
Bool 1, every other in-tree BA 50, ties by pack order.

**Rewrite hooks are a second, separate mechanism.** `ba_descriptor.h` also
declares `ba_wff_hooks<BA, Node>` and `ba_term_hooks<BA, Node>` — *defined and
empty*, unlike `ba_descriptor`, so a BA specializes neither, one, or both, in
its own `<ba>_ba_hooks_ext.tmpl.h`. Capabilities answer questions; hooks rewrite
trees, so their routing lives with the hooks (`try_wff_*` in `hooks_wff.tmpl.h`,
`try_term_cast` in `hooks_bf.tmpl.h`) rather than in the traits. A comparison
hook needs **two** folds: `try_wff_lt` asks "did some BA fold this", and
`pack_ba_type_has_wff_lt_hook` asks "does the owner define this operator at
all" — when the owner declines, the atom must be preserved with `get_raw`
instead of falling through to the generic Boolean definition.

To add a BA, copy `src/boolean_algebras/_template/` and follow
`docs/adding_base_bas.md`. A manifest declares everything the plugin owns —
sources, its grammar (`TAU_BA_GRAMMAR`) and its suites (`TAU_BA_TESTS`, with
`TAU_BA_TEST_REQUIRES_<target>` for a suite needing another algebra) — so no
central list names an algebra, `TAU_BAS_DEFAULT_ORDER` aside, which orders the
default pack. `tests/unit/test_ba_descriptor_pack_full.cpp` is
where each BA joins a pack so its descriptor is type-checked (its twin without
the `_full` suffix covers the smallest pack, sbf and tau, and the plugin
template and `tests/external_ba/`, each beside sbf, in every build), and
`tests/unit/test_ba_conformance.cpp` runs one battery against every algebra of
the configured pack, checking that the descriptor behaves rather than merely
compiles. `scripts/test-external-ba.sh` proves the out-of-tree path end to end:
it builds every suite that pack can run and checks the registered algebra
against the same contract. Test Release runs it (the job `linux-external-ba`).

Verify BA work against three configurations, not one: the default pack
(`release-tests`), `release-tests-bvonly` (`-DTAU_BAS=sbf,tau,bv`) and
`release-tests-nobv` (`-DTAU_BAS=sbf,tau,qint`) — the last is the only thing
exercising a capability fold's empty case. The `devel-tests-*` twins exist
for iterating.

### Tree Representation (`src/tau_tree*.h`)

`tau_tree<node_t>` is the central AST type. Key files:
- `tau_tree.h` / `tau_tree.tmpl.h` — tree structure
- `tau_tree_builders.h` — constructing trees
- `steps.h` — the numbers of steps: the step a read asks for, how far a formula reads, what a time constraint says at a step, a formula moved in time. No other source takes the step of a read apart (`test_read_steps`)
- `tau_tree_queries.tmpl.h` — querying/traversing trees
- `tau_tree_printers.tmpl.h` — pretty-printing
- `tau_tree_from_parser.tmpl.h` — parsing → tree conversion

### Satisfiability and solving

`src/satisfiability.h`: `is_tau_formula_sat` answers whether a specification is
**realizable** (some program meets it whatever the inputs do); the name is older
than the meaning. It asks the direct fixpoint route first, then the Tau fixpoints
of this file for `always` and `sometimes` that are not nested, then the LTL
pipeline. `api::realizable` asks the route and then the pipeline
(`is_ltl_aba_realizable`). `src/solver.h` finds values that satisfy a formula without time.
`src/normalizer.h` and `src/normal_forms.h` bring formulas to normal form and
eliminate quantifiers through `src/anti_prenex/` (`anti_prenexing::anti_prenex`).

### Quantifiers over functions (`src/second_order/`)

`ex f`, `all f`. `so_link` reads applications, `so_tau` translates and is called by
`anti_prenex`, `so_eliminate`, `so_closure`, `so_own`, `so_inner`, `so_prefix` and `so_horn` hold the rules,
`so_rules` the loop over them. What is left of a closed sentence `so_pointwise` asks over {0, 1}
and `so_cegar` decides with a SAT solver. An application is the call `@bf(f, x)` of a reserved name: a pass that looks
for unexpanded calls (`tau::ref`) has to leave out `second_order::is_application`.

`ex h:hemi<A,C>`, `<:r>:hemi<A,C>(t)`: operators, which are no functions and leave in a
pass of their own. `so_link_operators` reads them, `so_tau_operators` translates and is
called by `nso_rr_apply` and `anti_prenex`, `so_operators` and `so_types` hold the rules.

### Temporal decisions (`src/fixpoint_*`, `src/ltl_aba*`)

By default a temporal formula is decided by the **direct fixpoint route**, without
needing an external tool, and run by it unless it is made of plain `always` statements,
which need no game. A verdict whose game takes more than a first amount of work is asked of the LTL
pipeline below too, and the first answer counts: over finite traces `ltlsynt` runs
beside the game (`play_game`), over infinite traces a forked child runs the whole
pipeline while the game is played again from its start (`by_game_or_pipeline`). `fixpoint_reduction.h` builds a
parity game from the formula (no Tau type in it), `fixpoint_reading.h` prepares finite
traces and later starts, `fixpoint_route.tmpl.h` gives the letters their meaning.
`ltl_aba_data_game.tmpl.h` plays the game on the data.

The route also gives verdicts without strategies for some quantified
goals over infinite domains. See [Known LTL limitations](README.md#known-ltl-limitations).
A quantifier that remains around a temporal operator need not have
a propositional translation. For formulas that do, the **LTL pipeline**
can use Spot's `ltlsynt` to obtain the game of a propositional skeleton, and the same
data game plays it. `ltl_aba.h` (entry points), `ltl_aba_limits.h` (options),
`ltl_aba_helpers.tmpl.h` (routing: `sat_has_ltl_operators` /
`realizability_has_game_operators`, atom extraction), `ltl_aba_normalization.tmpl.h`
(past-operator compilation, oracle feasibility), `ltl_aba_synthesis.tmpl.h` (`ltlsynt`
process, HOA parsing), `ltl_aba_compositional.tmpl.h` (parts that share no output),
`hoa_label.h` (the one reader of HOA edge labels, and the folds every consumer reads a
label through), `product_walk.h` (the walk over the products of an "and"/"or"
expression that labels, static paths and half-space splits take in place of a list),
`hoa_scan.h` (the one scanner of HOA text, under both the strategy and
the synthesis game reader), `ltl_synth_game.h` (the reader of `ltlsynt`'s games),
`ltl_aba_builders.tmpl.h` (skeleton builders, the order in which the pipeline asks,
strategy to safety formula), `ltl_self_check.h` (a run that checks a verdict).
`aiger_export.h` and `tlsf_import.h` are the exchange formats.

### Code generation, revision and bindings

- `cpp_codegen.h` / `cpp_codegen.tmpl.h`, `codegen_strategy.h` and the per-BA `<id>_codegen.tmpl.h` files — emit a synthesized strategy as a C++ class. A program with 0/1 outputs only is self-contained; one that computes values of an algebra links the SDK. `tau_compile.*` writes and builds the artifact (C++23), whose `main.cpp` is data for `program_main.*`, the part of the library that runs it; `program_main.h` includes no other header of tau.
- `pointwise_revision.h` — revision of nested temporal formulas; the revision of a run is in `interpreter.tmpl.h` (`plan_update`, `pointwise_revision`, `plan_data_game_update`). `preferences.h` — an order of preferences on outputs.
- `parse_error_hint.h` — actionable hints for parse errors.
- `bindings/python/` — the nanobind module (`-DTAU_BUILD_BINDING_PYTHON_NANOBIND=ON`) and the ctypes C ABI (`-DTAU_BUILD_BINDING_PYTHON_CTYPE=ON`); the local `-arm64-all` presets cross build it too, taking the aarch64 venv `$TAU_SHARED_PREFIX/py314-aarch64` (`./dev dep-python-venv -DTAU_PYTHON_ARCH=aarch64`) when it exists, else the aarch64 Python of the multiarch layout (`cmake/toolchains/aarch64-linux-gnu.cmake`), which must be the binding's version too, and running its tests under qemu. CI builds and tests arm64 natively on an arm64 runner and uses no qemu.

### Heuristics (`src/heuristics/`)

Optimization passes applied before/during solving. Everything here works on
generic formula trees and names no BA — a pass belonging to one algebra lives
in that plugin instead (see below):
- `ex_subs_based_elimination.h` — existential substitution elimination
- `normalize_arith.h` — NORMALIZE_ARITH, the one spelling of a term of an arithmetic type; bv simplifies its terms with it
- `simplify_using_equality.h` — congruence-closure simplification
- `syntactic_path_simplification.h` — path-wise syntactic simplification
- `replace_at_current_step.h` — replacing a formula by its value at the current step only, never below a temporal operator, a quantifier or a constant
- `preprocess_placement.h` — parameters without an effect, kept because options and api setters name them

A BA's own passes live under its plugin, e.g.
`src/boolean_algebras/bv/heuristics/`:
- `bv_lowering.h`, `float_lowering.h` — the operators of `int[n]` and `float[e,p]` over `bv[n]`
- `bv_widening.h` — the older option `bv-widening`; the widths of `overflow off` are part of type inference (`src/ba_types_inference_off.tmpl.h`)

### Parsers

Grammars are written in `.tgf`: the language grammar in `parser/`, each BA's in
its own plugin (`src/boolean_algebras/<id>/parser/<id>.tgf`, declared by the
manifest's `TAU_BA_GRAMMAR`). The build generates their parsers with the `tgf`
tool it builds itself, into `<build>/generated/` — core's beside the include
path, a BA's under `boolean_algebras/<id>/parser/`. Nothing generated is
committed, so editing a `.tgf` and building is the whole loop; `./dev regen`
only builds the `tau_parsers` target of an existing build directory. Only the
configured pack's grammars are generated.

### Public API (`src/api.h`)

The external C++ API: parsing, decisions, `solve`, and a run as a value (`take_step`, `query`, `clone`, `checkpoint_of`, `restore`, `last_update`). Template specializations live in `api.tmpl.h`, `api.tmpl.string.h`, `api.tmpl.htref.h`, and `api.tmpl.overflow.h` (the overflow warnings).

### Execution & Interpreter (`src/interpreter.h`, `src/repl_evaluator.h`)

`interpreter.h` is the execution engine: it runs a Tau spec step by step, applies revisions and drives the synthesized strategy. Its data is sorted into groups (`run_fixed`, `run_revision`, `run_step`, `run_streams`, `run_call`) by what changes it; a new member goes into one of them. A failed step puts back `run_state` (revision, step and streams) and leaves `run_call`, what the call reports. `repl_evaluator.h` implements the REPL commands on top of it.

## Code Conventions

- `.tmpl.h` files contain template implementations (included by their corresponding `.h`).
- Task annotations: `TODO`, `DOING`, `IDEA`, `FIXME`, `REVIEW`, `DOCUMENTATION`, `MARK` with priority tags `(IMPORTANT)`, `(HIGH)`, `(MEDIUM)`, `(LOW)`, `(VERY LOW)`.
- External dependencies (CVC5, Boost, FTXUI, unordered_dense, the parser SDK, the host
  `tgf`, and the Windows curl) resolve through the store at configure time; a missing
  package is read from `TAU_STORE_REMOTE` or built from the preset.
- The parser library is a git submodule at `external/parser/`.

### Options

- Every limit, flag and BA option is an option of the options repository
  `idni::options()` (`external/parser/src/utility/options.h`). The core set is
  in `src/tau_options.h`, the options of the executable in `src/cli_options.h`.
- An option has one name for the command line, the REPL, the environment and
  the bindings. The environment variable is `TAU_` plus the name in upper case,
  with `-` as `_` (`time-limit` reads `TAU_TIME_LIMIT`).
  The options of the executable alone read no variable, except `color`, `cxx`
  and `sdk-dir`.
- A bad value of a variable is an error, and tau exits with 1. The CLI warns
  about a `TAU_` variable that no option reads and that is one edit away from
  the variable of one (`src/env_names.h`).
- A BA gives its `option_set` from `declared_options()` and binds each option
  to its field in `bind_options()`. Each name starts with `<type_name>-`
  (`bv-blasting`). The tau algebra uses the prefix `ba-`.

### Errors

- The library raises no exception. Every error travels in a `result<T>` report.
  `result<T>` lives in `external/parser/src/utility/diagnostics.h`. The tau
  helpers and the `TAU_TRY` macros live in `src/tau_diagnostics.h`.
- `limit_reached` (`src/global_limits.h`) is the one exception, and it never
  leaves an `api` entry or a binding.
- Never add a new `throw` site. Do not wrap a failed `result<T>` in an exception
  for a caller that still throws.
- A `result<T>` that reaches a function which still throws changes that
  function. Give the function a `result<T>` return type and follow the cascade
  to its callers.
- Never lose a report. Merge each child report with `merge`, `merge_take`,
  `TAU_TRY` or `TAU_TRY_OR`.
- A message that a report carries does not also go to `LOG_ERROR` or
  `LOG_WARNING`.
- A null pointer is a legitimate value. Only an error in the report means
  failure. Decide this at the definition of a function, never at a call site.
- Never lower the severity of an error to make a value fit. One exception
  applies. A search that tries several candidates and keeps the first success
  may demote the losing candidates. Do this only where the buffered reports
  fold into the successful result. Open a scope for each rejected candidate
  with `report::open`. Name the rejected candidate in a `label::value` attr.
  Pass the rendered tree through `truncate_for_message`. Put the result
  directly in the attr. `append_rejected_candidate` (`src/tau_diagnostics.h`)
  does all of this. A losing candidate is not a failure of the
  operation. A genuine failure stays an error.

### Comments

- Comment only what the code cannot state itself. If the line below already
  says it, delete the comment. One line where one will do.
- Describe the code as it stands — never what it replaced, which alternative
  was rejected, or the debugging that led here. The alternatives and the
  reasons of a design go into its page in `docs/design/`, and a comment may
  point there.
- Do prefer a comment where a reader could undo something by accident: a flag
  that must not be removed, an ordering requirement, a non-obvious platform or
  tool behaviour.
- **Never cite an identifier that does not exist.** `[SHAPE-Q-NN]` (in
  `tests/unit/parser/`), `AP-N` and `BA-N` are real test-case id conventions;
  do not invent lookalikes for code that has no id. A reference that resolves
  to nothing costs the next reader more than no reference at all.
- **Check every reference before you commit.** A comment must not name a file,
  a report, a ticket or an id that the repository does not hold. Grep for the
  reference. Keep it only when the grep finds the target in this repository.
  Delete it otherwise. A plan document or a review report outside the tree is
  never a valid reference, because the next reader cannot open it.
