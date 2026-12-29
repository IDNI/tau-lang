# Scripts

Helpers for building and testing Tau Language.

Run any script from the project root via `./dev`:

```bash
./dev <SCRIPT> [SCRIPT_OPTIONS...]
```

`./dev help` lists available scripts (everything in `scripts/*.sh`).

Shared build helpers ([`devrc`](../external/parser/scripts/devrc) with
`normalize_args`, `dev_entry`, `build_entry`, `preset_entry`, `test_entry`)
live in the parser submodule at `external/parser/scripts/`.

## How `./dev` handles arguments

[`dev`](../dev) runs `scripts/*.sh`. CMake drivers [`build.sh`](build.sh) and
[`preset.sh`](preset.sh) call `build_entry` / `preset_entry`, which invoke
`dev_entry` → `normalize_args` (single parse) and `resolve_jobs`.

All of the following may appear **in any order** on the command line:

| Token | Effect |
|-------|--------|
| `-D…` | CMake definition (passed to configure/build via `DEV_CMAKE`) |
| `Debug` / `Release` / `RelWithDebInfo` / `Coverage` | legacy build type |
| `-v` | verbose build |
| `--target NAME[,NAME…]` | build only these targets, a comma-separated list |
| `--keep-cache` | preset only: keep the CMake cache of the build directory instead of a fresh configure |
| `-G NAME` | sets `GENERATOR` (not `DEV_CMAKE`); legacy build defaults to Ninja; preset uses preset generator unless `-G` is passed |
| preset name (e.g. `release-tests`) | preset to configure |
| `run` | after preset build: run tests or `tau` |
| `--` | start of program args (e.g. for `tau`) |

Examples:

```bash
./dev preset release-tests run -DTAU_BUILD_TESTS=ON
./dev preset -DTAU_BUILD_TESTS=ON release-tests run
./dev build -v Debug --target test_bool -DTAU_BUILD_UNIT_TESTS=ON
./dev debug --target test_bool -DTAU_BUILD_UNIT_TESTS=ON
```

Use `--` to pass arguments to `tau` when using presets:

```bash
./dev preset release-tau run -- --help
```

## Parallel build jobs (`TAU_BUILD_JOBS`)

Resolution order:

1. A positive `-DTAU_BUILD_JOBS=N` on the command line (any position)
2. A positive `TAU_BUILD_JOBS` already in the environment
3. Computed by [`cmake/tau-jobs.cmake`](../cmake/tau-jobs.cmake) from the
   cores, the available memory and the compiler

Any other `-DTAU_BUILD_JOBS`, `0` among them, asks for step 3 and ignores the
environment. `./dev preset` and every configure, with or without `./dev`, take
this rule. `cmake/tau-jobs.cmake` also computes the heavy jobs
(`TAU_HEAVY_JOBS`, the depth of the Ninja pool `tau_heavy`) and the test jobs of
`run` (`TAU_TEST_JOBS`). Each of the three keeps a `-D` or environment value,
and `TAU_JOBS_MAX` caps the build and the test jobs.

`./dev preset` prints the three counts and exports the build jobs as
`TAU_BUILD_JOBS`; `-DTAU_BUILD_JOBS` is stripped before `cmake --preset`, so the
configure and the store producers it runs take the exported count. A positive
count also lands in the configure cache, in the typed spelling
`-DTAU_BUILD_JOBS:STRING=N`, which the strip leaves; any other run empties
that cache entry, so a `--keep-cache` configure takes the printed count too.
A store producer run by hand (`./dev dep-<dep>`) resolves its jobs with the
parser's rule: `-D`, else the environment, else half the cores.

## Dual build directories

| Path | Used by | Example |
|------|---------|---------|
| `build-${BUILD_TYPE}` | [`build.sh`](build.sh), `debug`, `release`, `packages`, … | `build-Release`, `build-Debug` |
| `build/<lowercase>` | [`preset.sh`](preset.sh), `cmake --preset` | `build/release`, `build/debug` |

Legacy wrappers are unchanged. Prefer presets for new work.

## Cleaning

- `clean [all]` — remove stray artifacts (`tau-config.cmake`, `Testing`); with
  `all`, also the build trees (`build/` and `build-*`). A bare `clean` never
  destroys a build tree, matching `external/parser/scripts/clean.sh`.

## Regenerating parsers

- `regen` — regenerate parsers from grammar files in `parser/`

## Building

- `build [<BUILD_TYPE>] [-v] [--target NAME[,NAME…]] [-G GENERATOR] [<CMAKE_OPTIONS>]`
- `debug`, `release`, `relwithdebinfo` — shorthand for `build`
- `coverage [<CMAKE_OPTIONS>]` — the `coverage` preset (gcc with
  `--coverage`), its tests, then the lcov report in
  `build/coverage-gcc/coverage`; it exits with the status of the tests
- `w64-debug`, `w64-release` — Windows cross-build (MinGW toolchain from parser)
- `clang <SCRIPT> …` — prefix any build script with clang compilers; the
  docker images take the compilers of their presets, so `clang docker` is
  refused
- `dep-oras` — the pinned oras client, verified by sha256, for reading the remote
  store. CI runs it; a local build needs it only with `TAU_STORE_REMOTE` set.
- `dep-python-venv [-DTAU_PYTHON_VERSION=3.14|3.15] [-DTAU_PYTHON_ARCH=<arch>]`
  — the shared Python venv the nanobind binding builds against (3.14.10 by
  default, 3.15.2 with `3.15`), on Linux, macOS and Windows (Git
  Bash). uv fetches the interpreter, the venv lands in
  `$TAU_SHARED_PREFIX/py314` (`py315`), and nanobind plus the platform's wheel repair
  tool (auditwheel, delocate or delvewheel) install into it with the venv's
  own pip. The script exports the interpreter as `TAU_PYTHON` to a CI job
  through `$GITHUB_ENV`. Without `TAU_PYTHON`, `./dev preset` takes this venv,
  and an arm64 cross preset `$TAU_SHARED_PREFIX/py314-aarch64`. A target arch
  needs a binfmt handler for that arch on the local host.
- `dep-cvc5`, `dep-boost`, `dep-curl`, `dep-spot`, `dep-tau-wheel`, `dep-tau-js`
  — the store producers configure runs itself; called by hand only to prefetch.
  Each has one script per target, `scripts/dep/<target>/<dep>.sh`, and one
  shared recipe, `scripts/dep/common/<dep>.sh`. `./dev dep-<dep>` runs the
  script of the `-DTAU_DEP_TARGET` target, else of the host, and a target
  without a script fails with the list of targets that have one. The id records
  `recipe_hash` of the target script and `recipe_common_hash` of the shared
  recipe. `dep-spot` builds the Spot CLI Tau execs, never
  links: MSYS2 UCRT64 g++ on `windows-x86_64-msvc`, MSYS2 CLANGARM64 clang++ on
  `windows-arm64-msvc`, the preset's compiler elsewhere, and
  a host whose `ltlsynt` on `PATH` passes configure's checks skips it entirely. `dep-cvc5` on
  `windows-x86_64-msvc` builds with the Visual Studio clang-cl, not the preset's
  compiler, with CaDiCaL from `cmake/cvc5-msvc/cadical.cmake` and GMP from a
  pinned vcpkg, and packages the cvc5 library without cvc5's parser library and
  binary; vcpkg builds GMP with the same clang-cl, through the overlay
  triplets of `cmake/cvc5-msvc/triplets/`. `dep-boost` on `windows-x86_64-msvc`
  builds with that clang-cl too, with b2's `clang-win` toolset.
- `dep-emsdk` — Emscripten SDK into `$TAU_SHARED_PREFIX/emsdk`; a wrapper around
  the parser's own script, so one install serves both repos
- `dep-chrome`, `dep-js-test-deps` — pinned Chrome for Testing and
  `puppeteer-core`, for the browser test suite. A configure with
  `-DTAU_BUILD_BROWSER_TESTS=ON` runs both itself, so they are rarely called by
  hand. Neither needs a system node: emsdk bundles node/npm/npx.
- `binding <BIND_LANG>` — build bindings (currently `python`)
- `compile <artifact-dir> [--preset <name>] [-D NAME=VALUE]... [-G <generator>]`
  — configure, build and copy an artifact directory that `tau gen` emitted,
  through the same `cmake/tau-compile.cmake` script `tau compile` runs. The
  artifact dir is the first argument. Without `--preset` the build is native
  and uses `build/release/sdk`, cmake's compiler and a Release build type.
  `--preset` names a platform or tau preset: the SDK is `build/<platform>/sdk`,
  or the installed box at `lib/tau/sdk/<platform>/lib/cmake/Tau`. `-D` and `-G`
  reach the emitted project configure, and a `-D` value wins over the preset.
  `TAU_SDK_DIR` names the SDK in both cases.

Build flags for legacy `build.sh`: `-v` (verbose), `--target NAME[,NAME…]`, `-G GENERATOR`.

### CMake presets

`preset [<PRESET>] [run] [<CMAKE_OPTIONS>]` — configure (fresh), build, and
optionally test or run `tau` via [`CMakePresets.json`](../CMakePresets.json).

```bash
./dev preset release-tests run
./dev preset release-all run
./dev preset release-tau run -- --help
./dev preset release-packages-deb
./dev preset release-packages-rpm
./dev preset release-w64-packages
./dev preset release-msvc-packages          # MSVC NSIS installer with the SDK box
./dev preset release-msvc-packages-zip      # MSVC zip
./dev preset release-w64-sdk-packages-deb   # SDK box only, DEB
./dev preset release-w64-sdk-packages-rpm
./dev preset release-wasm-sdk-packages-deb  # the wasm box, DEB
./dev preset release-wasm-sdk-packages-rpm
./dev preset release-arm64-sdk-packages-deb  # the Linux arm64 box, DEB
./dev preset release-arm64-sdk-packages-rpm
./dev preset release-arm64-tests run        # arm64 cross tests, under qemu
./dev preset release-msvc-all run            # clang-cl on the MSVC ABI, in build/release-msvc
./dev preset release-msvc-arm64-all run      # clang-cl, arm64 host only, in build/release-msvc-arm64
./dev preset debug-asan
./dev preset coverage
./dev preset release-wasm                        # wasm library (tau.js/.wasm/.esm.mjs)
./dev preset release-wasm-all-tests run          # C++ suite, REPL suite and js parity, under node
./dev preset release-wasm-all-tests-browser run  # the compiled suite in headless Chrome
./dev preset release-wasm-repl-tests run         # the REPL suite, run under node
./dev preset release-wasm-repl-browser           # wasm browser REPL (tau_repl_web.js)
./dev preset release-wasm-repl-tests-browser run # the REPL suite inside the browser REPL, in Chrome
./dev preset release-wasm-nothreads              # the same library without -pthread
./dev preset devel-wasm-all-tests run            # every wasm preset also has a devel- and a debug- twin
```

Default preset name is `release` if omitted.

Presets whose name contains **`package`** run `cpack -C Release` after build.
**`run`** runs `ctest` when a test preset of that name exists, otherwise the
`tau` of the preset's build folder (args after `--`). The folder and the test
preset come from `CMakePresets.json` (`cmake/tau-preset-info.cmake`).
`./dev preset <x> run` builds the preset first and then runs ctest. A direct
`ctest` runs the built binaries as they are and builds nothing.

## Where a template is compiled

Start with `aba_existential_feasibility` in
[`ltl_aba_normalization.tmpl.h`](../src/ltl_aba_normalization.tmpl.h).
Find its signature in [`pack_instances.def`](../src/pack_instances.def).
The first number is its ID, the second is a weight in bytes. Search for
`TAU_PACK_IS_797928621` in `build/release/generated/pack_shards`. With the
default eight shards it is in `instantiate_pack_shard_0.cpp`.
[`instantiate_pack_shard.h`](../src/instantiate_pack_shard.h) expands that
row into a definition. Its object goes into libTAU. Other units see
`extern template` through [`pack_extern.h`](../src/pack_extern.h).

[`tau-pack-shards.cmake`](../cmake/tau-pack-shards.cmake) puts each row in the
shard containing the midpoint of its weight. Adjacent rows share callees.
The list fits its recorded pack on 64-bit Linux with GCC or optimized Clang.
`-DTAU_PACK_SHARDS=0` and incompatible builds use `instantiate_pack.cpp`
and `program_main.cpp`. Both consume `pack_core.def`. A new unlisted function
still compiles at its callers. Only a fresh symbol survey can tell how much
repeated work it costs.

| Row | Who compiles it |
| --- | --- |
| Plain library row | Its shard. Tests can also instantiate it over either compatible fixture pack. |
| `_HOT` | Its shard, with inline use allowed elsewhere. |
| `_ONE`, `_HOT_ONE` | The named types only. Each concrete inner node gets one additional unit in builds with C++ suites. |
| `_FULL`, `_CG` | The library alone. Fixtures lack a required algebra or the code generation headers. |
| `TAU_TEST_PACK_INST` | The numbered test shard. For example, `bind_core_options<node<Bool>>` goes to `instantiate_test_pack_6.cpp` in TAU_test_pack. |
| `TAU_TEST_PACK_LIB` | libTAU with shards, the numbered test shard otherwise. |

### Rebuilding after one edit

With layered Clang and Python 3, `-DTAU_SPLIT_HEADERS=ON` replaces the library
shards with the units under `generated/split`. Edit the originals in `src`.
[`split-headers.py`](split-headers.py) caches each parsed header and moves
eligible node and pack templates with at least 400 non-whitespace body
characters. Inline functions, hot classes and definitions in several headers
stay shared. A private helper is moved with its callers. One that
`src/pack_instances.def` names gets a definition of its own, however short,
since other units see its `extern` declaration.

Look up the head in `plan.json` for the unit number. A new head follows its
predecessor. Existing heads keep their numbers until the counts change
(`TAU_SPLIT_UNITS=40`, `TAU_SPLIT_REST=8` by default). Only changed outputs
get new timestamps. The remaining explicit instantiations go to the
`split_rest_*` units. A change to a shared header can still rebuild every
reader. Suites with their own node use the original headers and TAU_test_fixtures.

### Updating the lists

* Run `python3 -I scripts/check-pack-lists.py .` for stale declarations, guards,
  parameter types and counts, duplicate IDs, missing test shards and owners.
  If a compiler points to an obsolete signature, fix or delete the row.
  `python3 scripts/mark-test-pack-owners.py BUILD` deletes failing rows and
  resolves addresses to symbols with `readelf`. Two spellings can name one
  function, and duplicate weak definitions can link without a warning.
* Use an unsplit Linux x86-64 Clang release build of the default pack with
  TAU_static built and `llvm-cxxfilt` 17 or newer. Run
  `python3 scripts/gen-pack-instances.py BUILD` to refresh weights and add
  functions (default threshold 1 KiB). It also runs the owner check.
  For fixture failures run `python3 scripts/mark-full-pack-entries.py BUILD`
  in a layered Ninja build with TAU_test_pch. Each round can expose more callers.
* To survey tests, build them with an empty `test_pack_instances.def` in a
  separate checkout. Its extern declarations hide the very symbols being
  counted. Run `python3 scripts/gen-test-pack-instances.py BUILD`, then the
  owner check. The default is eight or more objects and eight shards.
  Outside LP64 Linux, `test_pack_entries.def` uses portable source types.
* The split archive reveals missing inner instances. `--finish` compiles
  them with full headers, records them in `inner_found.txt` for the next
  plan and prints the `--add` command for `inner_lacks.txt`. Keeping
  `pack_inner_instances.txt` complete saves that extra compile on a fresh build.
  The library list alone cannot predict transitive calls below its size cutoff.

## Building release packages

- `packages` — legacy: DEB then RPM in `build-Release/packages`
- `w64-packages` — legacy: Windows NSIS and ZIP
- Preset: `./dev preset release-packages-deb`, `./dev preset release-packages-rpm`,
  `./dev preset release-packages-deb-gcc`, `./dev preset release-packages-rpm-gcc`,
  `./dev preset release-w64-packages`, `./dev preset release-msvc-packages`,
  `./dev preset release-msvc-packages-zip`

The deb and rpm packages split in two. `tau` runs and interprets specs.
`tau-sdk` compiles specs into programs and links against Tau. A gcc build
names them `tau-gcc` and `tau-sdk-gcc` (box `release-gcc`): an SDK links only
code of its own compiler family, so Linux ships a clang family and a gcc one,
and `tau-gcc` conflicts with `tau`.

A cross platform has its own SDK package: `tau-sdk-windows-x86_64-mingw`,
`tau-sdk-wasm32-emscripten` and `tau-sdk-linux-arm64`, one box each, no
executable. The presets
`release-w64-sdk-packages-deb`, `release-w64-sdk-packages-rpm`,
`release-wasm-sdk-packages-deb`, `release-wasm-sdk-packages-rpm`,
`release-arm64-sdk-packages-deb` and `release-arm64-sdk-packages-rpm` build and
package those boxes. The name carries `package`, so `./dev preset` runs `cpack`
after the build. The `arm64` box is the Linux arm64 target, cross-compiled from
x86 with clang; the `release-arm64-*` presets need `g++-aarch64-linux-gnu` (and
`qemu-user` to run their tests).

## Testing

- `test <TEST_NAME> [<CTEST_OPTIONS>]` — builds what one test runs in the
  `devel-tests` preset (`build/devel`): a C++ suite builds its own target, a
  shard `<suite>-<n>` its suite, a REPL case `tau`, any other test the whole
  preset. Then ctest runs the test, or every shard of a suite.
- `test-debug`, `test-release`, `test-relwithdebinfo` — build all tests + ctest
  (pass `-DTAU_BUILD_TESTS=ON` via each script; extra `-D` flags forwarded)
- `test-wine` — cross-build and run tests under Wine
- `tests/dev/test_dev_scripts.sh <source dir> <cmake>` (the ctest
  `test_dev_scripts`) runs `./dev` and these scripts from another directory,
  with a stub in place of every configure, build, ctest, git and docker call,
  so it builds nothing.
- WebAssembly: configure a wasm preset, then `ctest --test-dir build/<folder>
  -j 8` runs every test under node (Emscripten's toolchain sets node as the
  test emulator). The browser presets run their suite in headless Chrome
  instead; see `AGENTS.md`'s WebAssembly section for the full preset table.
- `test-with-tau-testnet [<PRESET>] [<CMAKE_OPTIONS>] [-- <PYTEST_ARGS>]` —
  clone [tau-testnet](https://github.com/IDNI/tau-testnet), build the Python
  binding from the current source, and run tau-testnet's pytest suite against
  it. Downstream mirror of the parser's `test-with-tau`. Defaults to the
  `release-binding-python` preset; any of the `*-binding-python*` presets
  work, and one without the binding is rejected after the build.

  `TAU_TESTNET_DIR` reuses an existing checkout instead of cloning into
  `./tau-testnet`. `TAU_TESTNET_PYTHON` picks the interpreter the venv is
  built from (default `TAU_PYTHON`, else `python3`); it must be Python 3.14,
  the version the binding is built for.

  The image runs the same script with `--build-arg TEST_TAU_TESTNET=yes`,
  after its own test suite. The release workflow sets it for the default
  pack.

  ```bash
  ./dev test-with-tau-testnet
  ./dev test-with-tau-testnet devel-binding-python-tests -DTAU_BUILD_JOBS=10
  ./dev test-with-tau-testnet -- -k test_consensus_time
  TAU_TESTNET_PYTHON=$(uv python find 3.14) ./dev test-with-tau-testnet
  ```

## Benchmarking

- `bench [OPTIONS] [PROFILE]` — runs tau under `/usr/bin/time` on every
  fixture of `tests/benchmark/fixtures/` and stores the results under
  `tests/benchmark/data/<profile>/<commit>/` (`./dev bench --help` lists the
  options).
- `bench-overload [<PRESET>] [<CMAKE_OPTIONS>] [-- <RUN_OVERLOAD_ARGS>]` —
  build the tau CLI and the nanobind module (preset `release-all` by default),
  then run the tau-overload benchmarks (`tests/benchmark/testnet/run_overload.py`)
  on them natively; the results go to `<build>/overload-results` unless `--out`
  is given. `TAU_PYTHON` names the interpreter (default the
  `./dev dep-python-venv` one), and `TAU_OVERLOAD_NO_BUILD=1` reuses the
  existing build. `tests/benchmark/testnet/overload-docker.sh` runs the same
  benchmarks in Docker.

  ```bash
  ./dev bench-overload -DTAU_BUILD_JOBS=10
  ./dev bench-overload -- --only dispatch-blowup --cap 60
  TAU_OVERLOAD_NO_BUILD=1 ./dev bench-overload -- --out build/overload-b
  ```
- `ci/measure-test.sh <dir> <command>…` — the launcher `-DTAU_TEST_MEASURE=ON`
  puts in front of every test process: GNU time appends the wall, user and
  system seconds, the peak resident set and the exit status of the process to
  `<dir>/<TAU_TEST_NAME>.jsonl`.
- `ci/benchmark-collect.py` — merges the junit of ctest, the per-case files of
  the doctest listener (`<build>/benchmarks/`) and the per-process files of the
  launcher (`<build>/measure/`) into one benchmark record; with `--kind pytest`
  it reads the junit and the `/usr/bin/time -v` output of a tau-testnet run.
  `./dev docker build-release-measured` and `./dev docker
  test-with-testnet-measured` produce both inputs.
- `ci/benchmark-compare.py` — compares a record with the records of its
  series before its commit (the median of the 5 before it is the baseline,
  the thresholds are in `ci/benchmark-thresholds.json`; a test process is
  compared only with the records in which it ran the same cases, so a suite
  that gains a case is judged by its cases), writes the markdown
  summary, the commit comment, the flags with their streaks and the GitHub
  annotations, and exits 2 at failure level. `ci/benchmark-store.py` stores a
  record on the `benchmarks-data` branch: the record, the series index with
  the totals per group, the history of the totals past the window of 60
  records and the list of series. A series is ordered by the commit date of
  its records, not by the date they were measured, and holds one record per
  commit. `ci/tests/` holds their unit tests over synthetic records.
- `ci/benchmark-report.sh <records dir> <worktree>` — what the report job of
  the Benchmarks workflow runs: compares and stores every record of the run
  on `benchmarks-data` and pushes the branch. When the report of another run
  pushed first, it starts again from the new tip. A comparison that crashes
  (any exit status but 0 and 2) leaves its record out, and the job fails.
- The Benchmarks workflow (`.github/workflows/benchmarks.yml`) runs all of this
  on every push to `devel` (not on pushes to `main`), and by hand (`gh workflow run
  benchmarks.yml -f commit=<sha|branch|tag>`) on any commit, whose record
  takes the commit's place in the series. A commit before 24b497ff, the first
  with the measuring build, gets it as `ci/measuring-backport.patch` (the
  build-side diff of the measuring commits, applied three-way), which reaches
  back as far as it applies. Test Release, Test Debug and tau-testnet take the
  same `commit` input from the Actions page (`gh workflow run test-release.yml
  --ref devel -f commit=<sha>`): the run checks out that commit, is named
  "Test Release on <commit>", and tau-testnet and the benchmarks take its
  wheel; the dashboard in `docs/benchmarks/`
  reads the branch at <https://idni.github.io/tau-lang/benchmarks/>.
  `?data=<url>` points the page at another data folder, such as a local one.
- `ci/tests/test_*.py` — the unit tests of the scripts in `ci/`, and
  `test_workflows.py`, which checks the workflows for what their schema
  cannot say (which Test Release jobs wait for an older run and which cancel
  it). The "Test · CI scripts" job of Test Release runs them all; the
  Benchmarks report runs the benchmark ones before it stores a record.
  `python3 -I scripts/ci/tests/test_workflows.py` runs one.

## Serving the browser REPL

- `tau-repl-serve [port] [build-dir]` — static server with the COOP/COEP headers
  `SharedArrayBuffer` needs and the right `application/wasm` MIME type. Defaults
  to `build/release-wasm-repl-browser`, which the `release-wasm-repl-browser` preset produces.

## Debugging

- `gdb <TEST_NAME> [<GDB_OPTIONS>]` — builds what the test runs in the
  `debug-tests` preset (`build/debug`) as `test` does, then runs it under gdb
- `gdb-tau`, `debug-tau`

## Dependency store

Configure resolves each dependency by a content id. The id is the SHA-256 of
the recipe fields, so a changed recipe gives a new id and never a stale hit.
Every build type gives a producer the release flags, so the `devel`, `debug`
and `release` presets use the same packages.

The local store keeps one folder for each entry:

```text
$TAU_SHARED_PREFIX/store/<dep>/<id>/manifest.json
$TAU_SHARED_PREFIX/store/<dep>/<id>/prefix/
$TAU_SHARED_PREFIX/store/<dep>/<id>.lock
```

The store has two tiers:

- The local tier is the folder above. A hit is used as it is.
- The remote tier is the OCI registry that `TAU_STORE_REMOTE` names. It holds
  one private artifact for each entry, tagged `<dep>-<id>`. Configure reads a
  local miss from the remote. When the remote also misses, or when
  `TAU_STORE_REMOTE` is not set, configure builds the dependency.

With `TAU_STORE_PUBLISH=ON` and `TAU_STORE_REMOTE` set, configure pushes each
entry it builds to the remote right after the build. A failed push stops the
configure. An entry from a local hit or a remote pull is not pushed.

`store-publish` sends the local entries to the remote. `TAU_STORE_KEEP` sets
how many entries of each dependency and variant stay in the local tier. The
variant is the manifest `target`, `compiler_id` and `cxxflags` (default 2).

Two files are the single definitions. Do not copy their rules into another
file:

- [`tau-store.cmake`](../external/parser/cmake/tau-store.cmake) defines the
  layout, the lookup and the publication of a local entry.
- [`tau-manifest.cmake`](../external/parser/cmake/tau-manifest.cmake) defines
  the input id, the manifest schema and the manifest check.

## Docker

See [`docker.sh`](docker.sh) — `docker tau`, `docker packages`, `docker w64-*`, …
`./dev docker help` lists every action, from the `#:` line above its case.

[`with-gh-token`](with-gh-token) authenticates the cvc5/boost clones and the
oras pull from the remote store when the image build is passed
`--secret id=gh_token`. It is extensionless because only `scripts/*.sh` are
`./dev` subcommands.

## Distributed builds (icecream)

[`icecc-terminal-log`](../external/parser/cmake/use-icecream/icecc-terminal-log) wraps a
command and tails icecc logs to stderr. Enable icecream via
`CMakeLocalLists.txt` (`use-icecream.cmake`).

```bash
external/parser/cmake/use-icecream/icecc-terminal-log ./dev release
```
