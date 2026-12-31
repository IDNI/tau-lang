![The TAU logo](/docs/images/Tau_Banner.png)

| Build type | Status                                                                                     |
|------------|--------------------------------------------------------------------------------------------|
| Release    | ![Release Build](https://github.com/IDNI/tau-lang/actions/workflows/test-release.yml/badge.svg) |
| Debug      | ![Debug Build](https://github.com/IDNI/tau-lang/actions/workflows/test-debug.yml/badge.svg)     |
| Benchmarks | ![Benchmarks](https://github.com/IDNI/tau-lang/actions/workflows/benchmarks.yml/badge.svg) · [dashboard](https://idni.github.io/tau-lang/benchmarks/) |

# Table of contents

1. [Introduction](#introduction)
2. [Installing the Tau Language Framework](#installing-the-tau-language-framework)
	1. [Linux](#linux)
	2. [Windows](#windows)
	3. [MacOS](#macos)
	4. [Python wheels, nightly builds and sources](#python-wheels-nightly-builds-and-sources)
	5. [Compiling the source code](#compiling-the-source-code)
	6. [Selecting Boolean algebras (`-DTAU_BAS=`)](#selecting-boolean-algebras--dtau_bas)
3. [Quick start](#quick-start)
   1. [Run a spec with the interpreter (`tau`)](#run-a-spec-with-the-interpreter-tau)
   2. [Generate and compile a spec (`tau gen`, `tau codegen`, `tau compile`)](#generate-and-compile-a-spec-tau-gen-tau-codegen-tau-compile)
4. [The Tau Language](#the-tau-language)
    1. [Tau specifications](#tau-specifications)
    2. [Full LTL operators](#full-ltl-operators)
    3. [Program-level combination of specifications](#program-level-combination-of-specifications)
    4. [Satisfiability and execution](#satisfiability-and-execution)
    5. [Boolean functions](#boolean-functions)
    6. [Quantifiers over Boolean functions](#quantifiers-over-boolean-functions)
    7. [Operators between Boolean algebras](#operators-between-boolean-algebras)
    8. [Bitvectors](#bitvectors)
    9. [Functions and predicates](#functions-and-predicates)
    10. [Constants](#constants)
    11. [Streams](#streams)
    12. [Variables and uninterpreted constants](#variables-and-uninterpreted-constants)
    13. [Type system](#type-system)
    14. [Abstract data types](#abstract-data-types)
    15. [Constant time constraints](#constant-time-constraints)
    16. [Pointwise revision](#pointwise-revision)
    17. [Reserved symbols](#reserved-symbols)
5. [Command line interface](#command-line-interface)
	1. [`tau` — interpreter and REPL](#tau--interpreter-and-repl)
	2. [`tau gen` (`tau codegen`) and `tau compile`](#tau-gen-tau-codegen-and-tau-compile--synthesis-to-executable-compiler)
	3. [`tau import-tlsf` — TLSF to Tau](#tau-import-tlsf--tlsf-to-tau)
	4. [When to use which](#when-to-use-which)
6. [The Tau REPL](#the-tau-repl)
	1. [Basic REPL commands](#basic-repl-commands)
	2. [REPL options](#repl-options)
	3. [Functions, predicates and input/output stream variables](#functions-predicates-and-inputoutput-stream-variables)
	4. [Memory related commands](#memory-related-commands)
	5. [Expression manipulation](#expression-manipulation)
	6. [Logical procedures](#logical-procedures)
	7. [Normal forms](#normal-forms)
	8. [Subformula selection](#subformula-selection)
	9. [Specification execution](#specification-execution)
7. [Web IDE](#web-ide)
	1. [Running the IDE](#running-the-ide)
	2. [IDE Features](#ide-features)
	3. [Grammar Integration](#grammar-integration)
	4. [Temporal Formula Visualization](#temporal-formula-visualization)
	5. [AI Assistant](#ai-assistant)
8. [Developer infrastructure](#developer-infrastructure)
	1. [Core synthesis algorithms](#core-synthesis-algorithms)
	2. [Supporting infrastructure](#supporting-infrastructure)
9. [The C++ API and language bindings](#the-c-api-and-language-bindings)
10. [The Theory behind the Tau Language](#the-theory-behind-the-tau-language)
11. [Known issues](#known-issues)
12. [Submitting issues](#submitting-issues)
13. [License](#license)
14. [Authors](#authors)
15. [Contributors](#contributors)


# **Introduction**

Tau is a language for executable formal specifications. A specification
states conditions on streams of inputs and outputs. Tau can check whether
a program can meet those conditions for every input and, when it finds
a strategy it can execute, run the program.

Specifications can themselves be stream values. A running program can
accept an update and keep the older requirements wherever they agree
with it. See [Pointwise revision](#pointwise-revision).

[Install Tau](#installing-the-tau-language-framework) or start with the
[quick start](#quick-start).


# **Installing the Tau Language Framework**

## **Linux**

Currently, we automatically build the following binary packages (AMD64 and
ARM64 architectures):

* deb (Debian/Ubuntu): [tau-0.8.6_amd64.deb](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-0.8.6_amd64.deb), [tau-0.8.6_arm64.deb](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-0.8.6_arm64.deb);
  SDK: [tau-sdk_0.8.6_amd64.deb](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-sdk_0.8.6_amd64.deb), [tau-sdk_0.8.6_arm64.deb](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-sdk_0.8.6_arm64.deb)
* rpm (Fedora): [tau-0.8.6.x86_64.rpm](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-0.8.6.x86_64.rpm), [tau-0.8.6.aarch64.rpm](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-0.8.6.aarch64.rpm);
  SDK: [tau-sdk-0.8.6.x86_64.rpm](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-sdk-0.8.6.x86_64.rpm), [tau-sdk-0.8.6.aarch64.rpm](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-sdk-0.8.6.aarch64.rpm)
* GCC family, deb: [tau-gcc-0.8.6_amd64.deb](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-gcc-0.8.6_amd64.deb), [tau-gcc-0.8.6_arm64.deb](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-gcc-0.8.6_arm64.deb);
  SDK: [tau-sdk-gcc_0.8.6_amd64.deb](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-sdk-gcc_0.8.6_amd64.deb), [tau-sdk-gcc_0.8.6_arm64.deb](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-sdk-gcc_0.8.6_arm64.deb)
* GCC family, rpm: [tau-gcc-0.8.6.x86_64.rpm](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-gcc-0.8.6.x86_64.rpm), [tau-gcc-0.8.6.aarch64.rpm](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-gcc-0.8.6.aarch64.rpm);
  SDK: [tau-sdk-gcc-0.8.6.x86_64.rpm](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-sdk-gcc-0.8.6.x86_64.rpm), [tau-sdk-gcc-0.8.6.aarch64.rpm](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-sdk-gcc-0.8.6.aarch64.rpm)

- `tau` runs and interprets specs.
- `tau-sdk` holds what `tau compile` builds a program against: the static
  library, its headers, `TauConfig` and the compile script.
- Both come in two compiler families, since an SDK links only code built by
  its own compiler family: `tau` and `tau-sdk` are built with clang, and
  `tau-gcc` and `tau-sdk-gcc` with GCC (box `release-gcc`), for each
  architecture. Install the family of the compiler you build programs with;
  `tau` and `tau-gcc` conflict, since both install `/usr/bin/tau`. Build the
  GCC packages with `./dev preset release-packages-deb-gcc` or
  `./dev preset release-packages-rpm-gcc`.
- `tau-sdk-windows-x86_64-mingw` is the same box for the Windows (MinGW)
  target. It is not a release package. Build it with
  `./dev preset release-w64-sdk-packages-deb` (or `-rpm`).
- `tau-sdk-wasm32-emscripten` is the same box for the WebAssembly target. It
  is not a release package. Build it with
  `./dev preset release-wasm-sdk-packages-deb` (or `-rpm`).
- `tau-sdk-linux-arm64` is the same box for the Linux arm64 target on an x86
  host. It is not a release package. Build it with
  `./dev preset release-arm64-sdk-packages-deb` (or `-rpm`). The ARM64 release
  packages carry the native `tau-sdk`.

Install the SDK for each platform you target: one box carries one platform's
archive, headers, bundled dependencies, presets and toolchain, and nothing of
another. All boxes share the prefix and install under
`/usr/lib/tau/sdk/<platform>/`.

The executable is installed in `/usr/bin/tau`.

## **Windows**

For Windows, we provide an installer and a zip file. Both hold `tau.exe`, the
Spot tools and the SDK box that `tau compile` builds with:

* Installer: [tau-0.8.6-windows-x86_64-msvc.exe](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-0.8.6-windows-x86_64-msvc.exe) (x86_64),
  [tau-0.8.6-windows-arm64-msvc.exe](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-0.8.6-windows-arm64-msvc.exe) (arm64)
* Zip file: [tau-0.8.6-windows-x86_64-msvc.zip](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-0.8.6-windows-x86_64-msvc.zip) (x86_64),
  [tau-0.8.6-windows-arm64-msvc.zip](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-0.8.6-windows-arm64-msvc.zip) (arm64)

To build the installer (NSIS) and the zip archive yourself, on a Windows machine
with the Visual Studio build tools, run `./dev` from a bash shell inside the
MSVC developer shell, whose clang-cl builds tau, and use
`./dev preset release-msvc-packages` and
`./dev preset release-msvc-packages-zip`; on an arm64 Windows machine, use
`./dev preset release-msvc-arm64-packages` and
`./dev preset release-msvc-arm64-packages-zip`. When no store holds the Spot
package of the target, configure builds Spot with MSYS2: its UCRT64 g++, or
its CLANGARM64 clang on arm64. From Linux, the MinGW cross-build gives an
installer and a zip of `tau.exe` alone, with no SDK box and no Spot tools,
with `./dev preset release-w64-packages` and
`./dev preset release-w64-packages-zip`.

## **MacOS**

For Apple Silicon (arm64) and Intel (x86_64) Macs, we provide a `.dmg`
installer and a `.zip` archive:

* Installer: [tau-0.8.6-darwin-arm64.dmg](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-0.8.6-darwin-arm64.dmg) (arm64),
  [tau-0.8.6-darwin-x86_64.dmg](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-0.8.6-darwin-x86_64.dmg) (x86_64)
* Zip file: [tau-0.8.6-darwin-arm64-MacOSFiles.zip](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-0.8.6-darwin-arm64-MacOSFiles.zip) (arm64),
  [tau-0.8.6-darwin-x86_64-MacOSFiles.zip](https://github.com/IDNI/tau-lang/releases/download/v0.8.6/tau-0.8.6-darwin-x86_64-MacOSFiles.zip) (x86_64)

To build the packages yourself, use `./dev preset release-packages-macos`.
The `.dmg` and the `.zip` hold `tau` and the Spot tools but no SDK box, so
`tau compile` on a Mac needs a tau built from source.

## **Python wheels, nightly builds and sources**

Every release also publishes the Python module as wheels for CPython 3.14
and 3.15, `tau_nanobind-<version>-cp314-cp314-<platform>.whl` and
`tau_nanobind-<version>-cp315-cp315-<platform>.whl`, for Linux x86_64 and
arm64 (`manylinux`), macOS arm64 and x86_64, and Windows x86_64 and arm64.
Install the one for your Python version and platform with `pip install <wheel>`;
it bundles the libraries the module needs.

Each night the head of `devel`, unless an earlier night has already packaged
it, is built into a draft prerelease `nightly-<date>`, with the same packages
and wheels as a release. Drafts are visible to the writers of the repository
only, and each one is deleted when it is 14 days old.

Spot (the `ltlsynt`, `autfilt`, `ltlfilt` and `ltl2tgba` tools the packages ship) and GMP
are under the GPL and the LGPL, so each release carries their sources and the
scripts that built them: `spot-<version>.tar.gz`,
`spot-build-scripts-<version>.tar.gz`, `gmp-<version>.tar.bz2`,
`gmp-build-scripts-<version>.tar.gz` and `gmp-vcpkg-port-<id>.tar.gz`.
The Spot tools are built with a few patches on top of the Spot release; the
patch files are in `spot-build-scripts-<version>.tar.gz`, and
`licenses/spot/PATCHES.md` of a package names them. The Windows packages ship
the MSYS2 runtime DLLs of the Spot tools, so the release also carries the
MSYS2 source archive of each (`mingw-w64-<name>-<version>.src.tar.zst`), which
`licenses/spot/RUNTIME-SOURCE.md` of those packages lists.

The wheels carry no Spot tools: for the formulas that need `ltlsynt`, set
`TAU_SPOT_BIN` to a folder of patched Spot tools, such as `/usr/libexec/tau/spot`
of a Linux package (see [Realizability algorithm](#realizability-algorithm)).
On Linux the module loads GMP and libcurl from the system (`libgmp.so.10`,
`libcurl.so.4`).

## **Compiling the source code**

To compile the source code you need a C++ compiler supporting C++23: GCC 13.3
or newer, or Clang 19 or newer. On macOS the presets build with AppleClang,
and the MSVC presets with the clang-cl of Visual Studio: tau does not build
with cl.exe, which cannot compile cvc5. You also need CMake 3.28 or newer.
`tau compile` builds against the tau SDK of the
running binary, with the compiler that built that SDK and a Release build
type. When that compiler is not at the path the SDK records, as with an SDK
built on another machine, it takes the compiler of the same name from the
`PATH`, then the usual name of its family (`g++`, `clang++`, `clang-cl` or
`cl`); with neither, the configure fails and asks for `--cxx`. `--cxx`
or `TAU_CXX` names another executable of the same compiler family (another
install, version or a wrapper such as `ccache`). The SDK refuses a compiler of
another family: GCC and clang mangle C++20 constrained templates differently,
and cl.exe and clang-cl return a `std::strong_ordering` differently, so the
artifact would not link or would not run. A compiler of the same family but
of another major version gets a warning. On Windows the SDK is built by
clang-cl, so an artifact builds with clang-cl too. `--preset` targets another
platform's SDK box.
The code dependencies are the parser library (the `external/parser`
submodule), the Boost C++ Libraries (including Boost.Log), FTXUI for the REPL,
unordered_dense, CVC5 (which needs GMP), libcurl, and Spot (`ltlsynt`,
`autfilt`, `ltlfilt`, `ltl2tgba`) for LTL synthesis. Tau runs the Spot tools
as programs and links none of them. The bitvector (`bv`) and half-open
polyhedra (`hsb`) algebras use CVC5. On Linux a build with CVC5 can
also use its SAT solver for [Boolean functions](#quantifiers-over-boolean-functions).
Other builds can expand the functions at 0 and 1. The core language
works without CVC5. Only the natural-language (`nlang`) algebra needs
libcurl.

On Ubuntu 24.04, the CI dependency set can be installed with:

```bash
./scripts/setup-ubuntu-ci-deps.sh
```

It installs Clang 19 and lld 19, which the default presets build and link with
(as `clang`, `clang++` and `ld.lld`), GCC/G++ 13 for the gcc presets, CMake,
Ninja, libcurl and, on amd64, Spot from the LRDE Debian repository. Boost,
cvc5 1.3.1 and the other libraries come from the local store described below.
When configuring tests, CMake checks the SHA-256 of the default doctest
header and downloads `v2.4.11` if it is missing or differs. The
script installs the current packages of Ubuntu 24.04; the Linux CI builds run
in the image of the [`Dockerfile`](Dockerfile), which pins CMake 3.28.3,
GCC 13 and Clang and lld 19.1.1.

For a native build outside packaging, configure keeps an `ltlsynt` on
`PATH` only when it is Spot 2.16 or later and passes four probes. A
Spot 2.16 to 2.16.3 without the patches, such as the LRDE package the script
installs, fails them, so configure takes the store's Spot and prints its folder
(`Spot from store: TAU_SPOT_BIN=<dir>`). Tau refuses an `ltlsynt` that fails a
probe, so a `tau` of the build tree needs `TAU_SPOT_BIN` set to that folder for
the formulas that need `ltlsynt` (see
[Realizability algorithm](#realizability-algorithm)).

Clone the repository:

```bash
git clone https://github.com/IDNI/tau-lang.git
```

All build and test operations go through the `./dev` helper, which dispatches to
the scripts in [`scripts/`](scripts). Run `./dev help` to list them,
and see [`scripts/README.md`](scripts/README.md) for the details of option
handling, parallel jobs and build directories.

The parser is a git submodule at `external/parser/`; `./dev` initializes it
automatically on first use.

Dependencies resolve from the local store at `~/.tau/store`. Configure reads a
missing package from the remote store named by `TAU_STORE_REMOTE` (a private GHCR
OCI artifact per entry) and, when that has none either, builds it with the preset's
compiler. `./dev store-pull` prefetches named entries and `./dev store-publish`
uploads the local entries the remote lacks.

To build the binaries, use the CMake presets declared in
[`CMakePresets.json`](CMakePresets.json). They build into `build/<build type>`
(for example `build/release`); a non-default toolchain adds `-gcc`, `-w64`,
`-arm64`, `-msvc` or `-msvc-arm64`, the wasm family `-wasm`,
`-wasm-nothreads` or `-wasm-repl-browser`, and the bv-only and no-bv packs
`-bvonly` or `-nobv`:

```bash
./dev preset release-tau               # the tau executable -> build/release/
./dev preset release-tau run -- --help # build it and run it
./dev preset devel-tau                 # unoptimized, with asserts -> build/devel/
```

The older wrappers `./dev release`, `./dev debug` and `./dev relwithdebinfo`
(into `build-Release/`, `build-Debug/` and `build-RelWithDebInfo/`) still work,
but the presets are the supported way.

To build with doxygen documentation, pass `-DTAU_BUILD_DOC=ON` to a preset:

```bash
./dev preset release-tau -DTAU_BUILD_DOC=ON
```

To build and run the test suites:

```bash
./dev preset release-tests run
```

To build the Python bindings (see
[The C++ API and language bindings](#the-c-api-and-language-bindings)), you
need the selected CPython version (3.14 by default) with nanobind installed.
`./dev dep-python-venv` builds such an interpreter in `~/.tau/py314`, where
`./dev preset` finds it; `TAU_PYTHON` names another interpreter:

```bash
./dev dep-python-venv
./dev preset release-binding-python
./dev preset release-binding-python-tests run
```

CPython 3.15 works too: give `-DTAU_PYTHON_VERSION=3.15` to both steps.

```bash
./dev dep-python-venv -DTAU_PYTHON_VERSION=3.15
TAU_PYTHON=$HOME/.tau/py315/bin/python3 ./dev preset release-binding-python -DTAU_PYTHON_VERSION=3.15
```

Once you have compiled the source code you can run the `tau` executable to
execute Tau specifications. It is in `build/<build type>` (for example
`build/release/tau`), or in `build-Release`, `build-Debug` or
`build-RelWithDebInfo` with the older wrappers.

The same binary also carries the `compile` verb, which turns a realizable
specification into a standalone executable (see
[Generate and compile a spec](#generate-and-compile-a-spec-tau-gen-tau-codegen-tau-compile)).

## **Selecting Boolean algebras (`-DTAU_BAS=`)**

Each Boolean algebra (BA) is a plugin, and a build contains the set — the
*pack* — chosen at configure time:

```bash
./dev preset release                              # the default pack
./dev preset release -DTAU_BAS=tau,sbf,bv         # only tau, sbf and bv
./dev preset release -DTAU_BAS=sbf,tau            # smallest useful pack
```

`tau` is the wrapper algebra that embeds a whole Tau spec as a value; the other
ids are base algebras, and a pack needs at least one. The default pack includes
every in-tree algebra with a manifest, `sbf,tau,qint,qlt,nlang,bv,hsb,str`, less the ones the target does
not support: a WebAssembly build drops `bv`, `hsb` and `nlang`, and naming one
of them there is an error. A BA's dependencies are declared in its own manifest, so
a pack without `bv` and `hsb` does not need CVC5, and one without `nlang` does
not need libcurl. Annotating a term with the type of an algebra the build does
not contain is an error that lists the types it does contain
(`<term>: the type <type> is not one of <types>`).

An older build folder can still name an earlier pack. For the default
pack, configure it again with `cmake -U TAU_BAS` and the usual arguments.

Some internal machinery — the state bits of an LTL synthesis — needs a type holding a plain 0 or 1. Which algebra provides it is the
*Boolean carrier*, chosen from an ordered preference:

```bash
./dev preset release -DTAU_BOOL_CARRIERS=bv,sbf,bool   # the default order
./dev preset release -DTAU_BOOL_CARRIERS=sbf           # prefer sbf even when bv is present
```

The first listed algebra the pack actually contains wins, so one order serves
every pack: with the default, a pack with `bv` carries bits in `bv[1]` and a
pack without it falls to `sbf`. Each decision narrows the choice to the
algebras its own formula uses: a specification over `sbf` alone keeps its
bits in `sbf` even in a pack with `bv`, so deciding it never starts the
bitvector solver, and one with a bitvector stream keeps `bv[1]`. When the
pack holds none of the listed algebras, configure warns, and the carrier is
the first algebra of the pack that can hold a bit.

To add an algebra — in-tree or from outside the source tree — copy
`src/boolean_algebras/_template/` and follow
[docs/adding_base_bas.md](docs/adding_base_bas.md).


# **Quick start**

Tau-lang offers two ways to execute a specification:

1. **Interpret** the spec directly — solve each time step on the fly.
   Use `tau`.  Best for iteration and REPL use.
2. **Compile** the spec to a standalone executable ahead of time.
   Use `tau compile`. An embedded table can run without further synthesis.
   See [when the program uses the specification](#generate-and-compile-a-spec-tau-gen-tau-codegen-tau-compile).

Both use the same spec language.  You can start with the interpreter while
authoring a spec and switch to the compiler for production.

New to Tau? [`docs/tutorial.md`](docs/tutorial.md) takes you in an afternoon from a
single rule to a program whose rules change while it runs.
[`docs/first_hour.md`](docs/first_hour.md) goes through four small programs in
the REPL: what they are allowed to do, what must also be true of them, and a run.

## Run a spec with the interpreter (`tau`)

```sh
# Start the REPL.
tau

# Or run a spec file directly.
tau spec.tau

# Or evaluate a REPL command inline.
tau -e "sat G(o1[t]:bv[8] = i1[t]:bv[8])"
```

Full [command-line reference](#command-line-interface).  The interpreter is
the right choice when you want to iterate on a spec, inspect intermediate
results, or run short jobs from the shell.

A spec file may hold several statements, each ended by a `.`:

```
# spec.tau
flip(x) : sbf := x'.
always o1[t]:sbf = flip(i1[t]).
always (i2[t]:bv[8] > { 100 }:bv[8] ? o2[t]:sbf = 1 : o2[t]:sbf = 0).
```

They are read as one specification, their conjunction: `A. B.` is `A && B`, with
the same verdicts and the same runs. Definitions and stream declarations may stand
before, between and after them. Each statement says for itself when it holds: no
`always` is added, and one that reads a time `t` outside every temporal operator
is refused and named, whatever the others say. A term beside a formula is an
error, and all statements are read under one [overflow mode](#typed-widths-overflow-off)
and one [rounding mode](#floating-point), so an `overflow` or a `rounding`
directive stands before the first of them. The same holds for
a specification given to the API, for an update, for a rule on an input stream
(`i0[0] : tau := always o5[t] = 1. always o6[t] = 0.`) and inside a constant,
`{ always o1[t] = 0. always o2[t] = 1. }:tau`; there a `.` between two statements
is followed by a space or a new line. **On a line of the REPL a `.` ends the
command**, so there `run A. B.` runs `A`, and then reads `B` as a command of its
own: write `run A && B`. Without `: sbf`, `flip` would take its type from its call, and be
of type `sbf` as well (see [The type of a definition](#the-type-of-a-definition)).
The number one over `bv[8]` stands in braces, `{ 1 }:bv[8]`: a
bare `1` is the top of the type, all bits set, which is 255 there (see
[`0` and `1` in bitvectors](#0-and-1-in-bitvectors)).

## Generate and compile a spec (`tau gen`, `tau codegen`, `tau compile`)

A spec becomes a standalone program in two steps. `tau gen` (also spelled `tau
codegen`) parses the spec, prepares its execution exactly as the interpreter
does, and writes a small CMake project next to the spec (`<spec.tau>.build/`): one
`main.cpp` that holds the spec, or the machine of its strategy, for the run loop
`tau <spec>` uses, which is in the tau library, plus a `CMakeLists.txt` that links the tau SDK and a `CMakePresets.json`
with one preset per platform (with the `platforms.json` and the
`cmake/toolchains/` files those presets read). `tau compile` runs `gen` and
then configures and builds that project with the SDK script, and copies the
program to the requested path. By default the program follows `run` when
`run` can build a program. Where a
finite machine of the data game's strategy plays in each of its cases the value that
`run` takes there, the program
carries that machine if it has at most `--compile-max-table-edges` table
entries (400 by default) and the table can represent all its tests and
outputs. A table can hold `sbf`, `bv`, `int`, `float` and `qlt` constants,
a `str` constant that is a single string, and a `qint` constant whose
printed form has at most 5,000 characters. A program that revises itself through `u`, reads `this` or
cannot use such a table executes the embedded specification as `run`
does. A warning says why. A program that carries
the machine of `run` fixes and prints the depth-zero constants of its
specification just as `run` does before its first step.

When `run` builds no program, `gen` can still use the machine from the
game that decided the specification. Any positive table limit permits
this machine at any size. Zero forbids it. The same translation of
`-`, `&&&` and `|||` and the same choice of uninterpreted constants
apply as in `run`. In this case `gen` reports the choices in a warning.
If the machine cannot be written, generation fails. Without a machine,
`gen` reports UNREALIZABLE, the reason there was no verdict, or why
the realizable specification has no strategy it can play.

Each data game move counts as one table entry. For a Spot edge the
table counts each alternative in the guard separately, one per
conjunction of tests.

```sh
# 1. Write a spec (mirror-input example).
echo 'G(o1[t]:bv[8] = i1[t]:bv[8]).' > spec.tau

# 2. Emit the artifact only, or emit and build in one command.
tau gen spec.tau          # `tau codegen spec.tau` is the same command
tau compile spec.tau -o sim

# 3. Run it: it reads inputs and prints outputs like the interpreter does
#    and exits when its input closes.
./sim
```

The program prints its errors and warnings on stderr, those of `run` about the
specification among them, each time it starts. Unlike `tau`, it prints
its benchmarks (the timed report of the run) only with `-b` / `--benchmarks`.
It takes the `-h`, `-v`, `-l`, `-S` and `-q` options of `tau`, `--print-spec`,
which prints the Tau specification it was compiled from, and every core and
algebra option by its long name (`--time-limit 60`) or its `TAU_` variable.

A spec file may be `-`, which reads stdin.  Use `-` once in a `tau gen` or `tau
codegen` file list. A spec path that names a directory is an error ("Cannot
open file"), and so is an empty spec ("Spec file is empty").

`tau gen <spec.tau>... [-o, --output-dir <dir>]` (also `tau codegen`) takes one or more spec
files. Each spec writes its own `<spec.tau>.build/`. A spec from stdin has no name,
so it writes `a.build/`. `-o` (`--output-dir`) names one output directory. It is an error with
more than one spec file. The output directory must be empty or carry the
`.tau-artifact` file that `tau gen` writes there, so `-o` cannot name a
directory of other files.

`tau gen --aiger <spec.tau>` writes the AIGER circuit (ASCII `aag`) of a
controller for the spec instead, to `<spec>.aag` (`a.aag` for stdin, the `-o`
path when given). The spec must be LTL over `bv[1]` streams (a circuit is one
linear-time controller), with no uninterpreted constant and no update stream `u`,
under `ltl-semantics infinite` (a circuit follows a strategy over infinite traces).
The circuit is the strategy of the [direct fixpoint route](#direct-fixpoint-route):
a latch for each bit of the number of its state and for each earlier value it
reads, and a gate for each node of the decision diagrams of its functions. Its
inputs and outputs are the input and output streams by name. For example, the
circuit of `G(o1[t]:bv[1] = i1[t]:bv[1] * i2[t]:bv[1])` is one gate:

```
aag 3 2 0 1 1
2
4
6
6 4 2
i0 i1
i1 i2
o0 o1
```

An output that disappears during normalization gets the constant 0. An input
that disappears is omitted. Where the strategy leaves a choice, the circuit
and `run` can choose different values. An unrealizable spec has no
circuit. Plain `always` statements still use the direct route with
`ltl-fixpoint-route off`. Where the direct route gives no circuit,
`ltlsynt --aiger --verify` synthesizes and checks one from a formula over the
bits of its streams. The spec's atoms must then compare bits (`=`, `!=`, `<`, `<=`, `>`, `>=` of terms with
`'`, `&`, `|`, `^`, the one-bit arithmetic, which is Boolean (`+` and `-` are `^`, `*` is
`&`), `0` and `1`), and when its verdict and the one of `realizable` differ, nothing is
written. Tau also refuses a circuit that omits a required output or names it twice.
A fixed position `x[k]` is read when the run reaches step k, as by `realizable`. Where the
circuit is made from the strategy of `ltlsynt`, an input at a fixed position after step 0
is refused.
With `--ltl-self-check-steps N`, Tau also plays the final circuit from either
route for N steps on generated inputs. If the trace violates the specification,
Tau reports the step and writes no circuit. This check is off by default.
`--machine` beside `--aiger` builds no program: the circuit is written and a
warning says the option is ignored.

`tau gen --machine <spec.tau>` (also `tau compile --machine`) builds the
program from the same strategy, which it plays as a table. Where the direct
route gives no machine, `ltlsynt --verify` synthesizes and checks one.
Playing this table needs no Spot or solver at startup. A nonempty
`TAU_OUTPUT_PREFER` runs the embedded specification instead, with the
requirements of `run`. Like the circuit, the table is a controller of the spec, not
necessarily the one `run` executes: an output the machine leaves free is 0.
A spec the `--aiger` export refuses, a pack whose bit type is not `bv[1]`,
or a machine with more edges than `--compile-max-table-edges` gets the program
that follows `run`, with a warning that names the reason. `tau gen` and
`tau compile` print the warnings of a successful build, with or without
`--machine`.

`tau compile -` reads the spec from stdin. With no `-o`, it writes the
artifact to `a.build/` and the program to `a.out` (`a.exe` for Windows). With
`-o <exe>`, it writes the program to `<exe>` and the artifact to
`<exe>.build/`. A program for Windows (built on Windows, or for a `-w64` or
`-msvc` `--preset` platform) whose name has no extension gets `.exe`, as gcc
names it there. A spec path with no extension is its own default program
path, so `tau compile` refuses it without `-o`.

| `tau compile` option | Description |
|--------|-------------|
| `-o, --output <path>` | executable path, with `.exe` added for Windows when it has no extension. The default is the spec file path without extension, or `a.out` / `a.exe` for stdin |
| `-c, --cxx <compiler>` | C++ compiler for the emitted project, of the compiler family that built the SDK (another family is refused at the configure). The default is `TAU_CXX`, else the compiler that built the SDK for a build on this machine (found on the `PATH` by its name, then by the usual name of its family, when it is not at its recorded path), or the toolchain of a cross `--preset` platform; `--cxx` wins over `TAU_CXX` |
| `--preset <name>` | target platform or `./dev preset` name. Without it the build is native and uses the SDK of the running tau |
| `--sdk-dir <dir>` | directory of the tau SDK, the directory that holds `TauConfig.cmake`. The default is `TAU_SDK_DIR`, else the SDK found beside the running tau; `--sdk-dir` wins over `TAU_SDK_DIR` |
| `-D NAME=VALUE` | cmake cache variable for the emitted project configure (repeat as needed). A value wins over the preset |
| `-G <generator>` | cmake generator for the emitted project configure |
| `--machine` | play a verified machine of a `bv[1]` LTL spec as a table (see `tau gen --machine` above) |

The cmake build has no timeout of its own: it runs to its end, or stops, and
the compile fails, when the command reaches its `--time-limit` (the time it has
left) or `--memory-limit`, as in `tau --time-limit 3600 compile spec.tau`.
`--compile-build-timeout` is retired and has no effect.

Without `--preset`, `tau compile` builds for the machine tau runs on. It uses
the tau SDK of its own build folder (`<build>/sdk`) or the installed box beside
the binary, found by the path of the binary. The compiler that built the SDK
builds the artifact (see `--cxx` above). The build type is `Release`, unless a
`-DCMAKE_BUILD_TYPE=<type>` is given. `-D` and `-G` reach the configure. A
WebAssembly build of `tau` starts no other program, so its `tau compile`
fails.

With `--preset <name>`, `tau compile` targets another platform. A platform is
the build folder name `./dev preset` uses: `release`, `devel`, `debug`, and
their `-gcc`, `-w64`, `-arm64`, `-msvc`, `-msvc-arm64`, `-wasm` and
`-wasm-nothreads` twins. `-msvc` is the clang-cl build for the MSVC ABI; tau
does not build with cl.exe, which cannot compile cvc5. `-msvc-arm64` is the
same build for Windows arm64, and it builds on an arm64 Windows host only.

Any other `./dev preset` name maps to the platform of its build folder, so
`--preset release-msvc-all` builds with the `release-msvc` platform. An unknown
name fails and lists the platforms before any SDK lookup.

Each platform has an SDK at `build/<platform>/sdk/`. Build that platform first
with `./dev preset <platform>`. An installed box lives at
`<prefix>/lib/tau/sdk/<platform>/`; install `tau-sdk`, `tau-sdk-gcc`,
`tau-sdk-windows-x86_64-mingw`, `tau-sdk-wasm32-emscripten` or
`tau-sdk-linux-arm64` for the platform you target. On Windows the installer
and the zip carry the `-msvc` box.

The build runs the SDK script `cmake/tau-compile.cmake`. The same script serves
the CLI and `./dev compile <dir>`. Without a preset both build natively: the
CLI uses the SDK of the running binary and `./dev compile` uses
`build/release/sdk`, with the compiler that built the SDK and a Release build
type; a preset of this machine's platforms takes that compiler too. For a
preset build the script configures with the artifact preset, uses the SDK box
of the target platform, and checks its toolchain record against the host
toolchain, so a cross build names the toolchain it needs.

The emitted project's `CMakePresets.json` carries one preset per platform and no
path of the machine that ran `tau gen` (`tau codegen`). The project finds its
box at configure time: `TAU_SDK_DIR` names the SDK box (the directory holding
`TauConfig.cmake`), and `tau compile` and `./dev compile` pass a source-tree box
as `-DTau_DIR`. A missing box fails with `no SDK for <platform>; install
tau-sdk<suffix> or build it with ./dev preset <platform>`, where `<suffix>`
names the package of the box: empty for the clang and the `-msvc` boxes,
`-gcc`, `-windows-x86_64-mingw`, `-wasm32-emscripten` or `-linux-arm64`.

No build, store or source path goes into `tau`.

The exit code is `0` when the program was built and `1` on any failure; the
reason (parse error, UNREALIZABLE, a refusal, a time or memory limit, a
`cmake` configure or build failure) is in the error message
(`compile: spec is UNREALIZABLE`, a parse error, `compile: the cmake build
failed` with the end of the cmake log `<artifact>/compile.log`), not in a
dedicated code.  A spec without a strategy is called UNREALIZABLE
only when `realizable` would answer F; when `realizable` gives no verdict the
message gives its error: a refusal with its reason, the time or memory limit
it reached, no verdict from the synthesis backend (a missing tool such as
`ltlsynt`, or an internal error), or, in the cases named as not decided
(see [Satisfiability](#satisfiability)), an UNKNOWN that says why.
The global options, the limits among them, are given before the verb
(`tau --time-limit 120 compile spec.tau`).

In [the reactive program example](examples/reactive_program/) the
Makefile runs `tau compile` and the C++ driver shows how to use the
`tau_program` class.
`examples/ask_check_again/` is a program that decides what to ask a language model next
(see [str](#str--strings-compared-for-equality)): its host runs it interpreted or compiled.

**Correctness**: synthesis produces a program whose behaviour is consistent
with the specification on every input trace. An unrealizable specification
is rejected before anything is compiled.

A specification already revised can be compiled like any other.
A program that revises itself through `u` executes the embedded
specification as `run` does, revisions included.

See the [command-line reference](#command-line-interface) for the `tau`
options.

---

After [installation](#installing-the-tau-language-framework), type
`tau` to open the REPL. A specification describes a set of programs.
When you [run](#satisfiability-and-execution) it, Tau chooses one
program from that set if it can build a strategy.

For example, the following specification:

```
G(o1[t] = 0)
```

states that the output `o1` at all time points `t` has to be `0`. Similarly, the
following specification:

```
G(o1[t] = i1[t])
```

states that the output `o1` has to be the same as the input
`i1` at all time points `t`.
In the above examples, `o1` and `i1` are [streams](#streams). They are used to define
the inputs and outputs of the specification. The `G` ("globally", also written
`always`) makes the statement hold at every time point. The time variable `t`
must always stand under a temporal operator: a bare `o1[t] = 0` is refused as
too open (see [Tau specifications](#tau-specifications)).

An example of how to define input and output streams is the following:

```
i1 : tau := in console
o1 : tau := out console
```

In the above case we specify that `i1` and `o1` are of type `tau`, namely that
they are Tau specifications, and they take values from the console (e.g. stdin/stdout).
The type defines from which Boolean algebra the values come from. The `tau` type is a unique
property of the Tau language because it enables Tau specifications to reason over
Tau specifications themselves abstracted as Boolean algebra elements.

You can also define files as input or output streams:

```
i1 : tau := in file("input.in")
o1 : tau := out file("output.out")
```

The above two examples, `G(o1[t] = 0)` and `G(o1[t] = i1[t])`, define one program each
(there's a caveat in this statement, but we shall ignore it here). This is not
always the case. An example
of a Tau specification that specifies infinitely many programs is

```
G(o1[t] & i1[t] = 0)
```
because many different assignments to `o1[t]` can be chosen as valid output. Each choice
represents one program.
Here `&` denotes conjunction in the Boolean algebra from which the inputs and outputs
are taken from. This specification says that the conjunction has to be empty.

Clearly, you can consider more complicated specifications, e.g.:

```
G([t > 0] -> (o1[t] & o1[t-1] & i1[t] = 0 || o1[t] = i1[t]))
```

which states that at each point in time after the first, either the conjunction
of the current output with the previous output and with the current input, has
to be 0, or, the output has to equal the input. There is no previous output at
step 0, so a read of it must be guarded by `[t > 0]` (see
[Lookback initialization](#lookback-initialization)). Note the difference between [Boolean (algebraic
operations)](#boolean-functions) and [Logical operators](#tau-specifications).
The former include `&`, `|`, `^` and `'`, and the latter `&&`, `||`, `^^`,
`->`, `<->` and `!`.

In order to simplify the process of writing and running Tau specifications, we allow
[function and predicate definitions](#functions-and-predicates),
possibly by means of recurrence relations.
The following is a simple predicate defined by a recurrence relation,
which takes as argument a Tau term:

```
f[0](y) := T
f[n](y) := f[n - 1](y)
```

which you can use in your specification as follows:

```
G(o1[t] = 0 && f(i1[t]))
```

Also, you can use the following function definition by a recurrence relation:

```
g[0](y):sbf := 0
g[n](y):sbf := g[n - 1](y)'
```

which defines a function (rather than a predicate) and alternates between 0 and 1
depending on the parity of n in the `sbf` Boolean algebra (see below in [Type System](#type-system)).

In the [demos](https://github.com/IDNI/tau-lang/tree/main/demos) folder you
can find lots of examples regarding how to use the Tau Language, its semantics
and workings.

# **The Tau Language**

A specification relates inputs and outputs at steps numbered from 0.
For example, `G([t > 0] -> o1[t] & o1[t-1] & i1[t] = 0)` requires
the current output, the preceding output and the current input to
have empty intersection at every step after the first.

A specification can itself be a value of the Boolean algebra of
[sets of programs](#program-level-combination-of-specifications).
A running program can check such a value before accepting it as an
[update](#pointwise-revision).

## **Tau specifications**

At the top level, a Tau specification (we also say `spec`) is a formula
(`local_spec` in the grammar below), typically a collection of
`G` ("globally") and `F` ("finally/eventually") statements applied to *local specifications*,
combined by the logical
connectives *and*, *or* and *not*, denoted by `&&`, `||` and `!` respectively.
For example a well-formed Tau specification is
```
(G local_spec1) && (F local_spec2)
```
where *local_spec1* and
*local_spec2* are formulas as described below.
We say local specification because a formula without a temporal operator can
only talk about a fixed (though arbitrary) point in time.

In order for a specification to communicate with the outside world, so-called *streams*
are used. Those streams come in two flavors: input and output streams. Input
streams are used in a `local_spec` to receive input from a user, while output streams
are used for presenting output to a user. A declared stream may have any name.
An undeclared one is an input when it is `this` or starts with a lower-case
`i`, an output when it is `u` or starts with a lower-case `o`, and any other
undeclared name is refused; the names `i1`, `o1`, ... used throughout this
document follow that rule (see section [Streams](#streams)). In the REPL
a typed stream declaration or a stored definition can fix a stream's type
across lines. A type inferred only for a question lasts to the end of
the line. Each stream in the specification
is associated with a relative or constant point in time.
For example the output stream variable `o1[t-2]` means
"the value in output stream number 1 two time-steps ago". So `o1[t]` would mean
"the value in output stream number 1 at the current time-step". Likewise, for
input stream variables like `i1[t]`. It means "the input in the input stream
1 at the current time-step". Input streams can also have an offset in order to
speak about past inputs. For example `i2[t-3]` means "the input in the input
stream 2 three time-steps ago". For further detail about streams, please refer
to section [Streams](#streams).

In all above cases, `t` is a free variable and refers to the current time at
each point in time. The key point now is that a `G` (globally) statement will
quantify all scoped `t` universally, while an `F` (eventually) statement will
quantify them existentially. For example the specification `G o1[t] = 0` says
that at all time-steps the output stream number 1 will write `0`. Similarly,
the specification `F o1[t] = 0` says that there exists a time-step at which
the output stream 1 will write `0`. When executing a Tau specification, the
first time-step is always 0.

The time variable `t` of a specification must stand under a temporal
operator. A specification, or a conjunct of one, that reads a stream at a
relative step (`o1[t]`, `o1[t-1]`, `[t > 2]`) outside every temporal operator
is refused as too open. This also applies inside a constant such as
`{ o1[t] = 0 }:tau` and to a value typed for a stream of type `tau`. Write
`G(o1[t] = 0)`: no command adds an `always`.
A `G` over one conjunct does not
bind another, so `o2[t] = 1 && (sometimes o1[t] = 1)` is refused and
`(always o2[t] = 1) && (sometimes o1[t] = 1)` is accepted. Fixed steps such as
`o1[0] = 1` need no temporal operator, nor does a part that reads no stream
(`<:c> = 0 && (sometimes o1[t] = <:c>)`), and a definition whose body reads a
stream at a relative step is accepted where it is called under one.

Formally, a specification is a (possibly empty) list of definitions followed by
its *main* part, a formula or a term. Several formulas, each ended by a `.`, are read
as their conjunction, with definitions also between and after them (see
[Run a spec with the interpreter](#run-a-spec-with-the-interpreter-tau)):
```
spec        => [ definitions ] (semantic_spec | term) [ "." ]
             | [ definitions ] semantic_spec
               ("." (semantic_spec | function_def | predicate_def
                     | stream_def | type_def))+ [ "." ]
definitions => ( (function_def | predicate_def | stream_def | type_def
                  | overflow_directive | rounding_directive) "." )+
semantic_spec => local_spec | "-" semantic_spec | "(" semantic_spec ")"
               | semantic_spec "&&&" semantic_spec
               | semantic_spec "|||" semantic_spec
```
where an `overflow_directive` is `overflow on` or `overflow off`, a
`rounding_directive` is `rounding` and the name of a [rounding mode](#floating-point),
`type_def` declares an abstract data type (see
[Abstract data types](#abstract-data-types)), a `semantic_spec` combines whole
specifications with the operations of type tau, `-` the complement, `&&&`
the intersection and `|||` the union of their sets of programs, above every
operator of a formula (see
[Program-level combination of specifications](#program-level-combination-of-specifications)),
a `term` main part of type `tau` is a value that needs a comparison
to make a formula (see [Values of type tau](#values-of-type-tau)),
and `local_spec` is a formula defined by the rules:

```
local_spec => ("(" local_spec ")")
            | (("sometimes" | "<>" | "F") local_spec)        -- eventually
            | (("always"    | "[]" | "G") local_spec)        -- globally
            | (local_spec ("U" | "until")      local_spec)
            | (local_spec ("R" | "release")    local_spec)
            | (local_spec ("W" | "weak_until") local_spec)
            | (local_spec ("S" | "since")      local_spec)   -- past LTL
            | (local_spec ("T" | "trigger")    local_spec)   -- past LTL
            | (("O" | "once" | "H" | "historically") local_spec)   -- past LTL
            | (local_spec "?" local_spec ":" local_spec)
            | ("all" variable ("," variable)* local_spec)
            | ("ex"  variable ("," variable)* local_spec)
            | (local_spec "->"  local_spec)
            | (local_spec "<-"  local_spec)
            | (local_spec "<->" local_spec)
            | (local_spec "||"  local_spec)
            | (local_spec "^^"  local_spec)
            | (local_spec "&&"  local_spec)
            | ("!" local_spec)
            | (term "=" term) | (term "!=" term)
            | (term "<" term) | (term "!<" term) | (term "<=" term) | (term "!<=" term)
            | (term ">" term) | (term "!>" term) | (term ">=" term)| (term "!>=" term)
            | (term "<=" term "<=" term)
            | time_constraint
            | predicate
            | T | F
```
The naming conventions for `variable` are discussed in
[Variables and uninterpreted constants](#variables-and-uninterpreted-constants).
Furthermore, `term` is discussed in the sections
[Boolean functions](#boolean-functions) and [Bitvectors](#bitvectors).
Note that `always` and `sometimes` are ordinary formula-level operators, and no
specification is read inside an implicit `always`. A specification starts at
step 0: one that reads `t` outside every temporal operator is refused as too
open (see above); a formula, or a conjunct of one, without a future operator,
such as `H (o1[t] = 0)` or `(o1[t] = 1) S (o2[t] = 1)`, is a statement about
step 0 only, as in TLSF and LTL, and each command warns about it and suggests
writing `always (...)` around it to state it at every step; and
`(o1[t] = 1) U [t = 0]` is satisfiable as written and unsatisfiable inside `G(...)`.
The `predicate` non-terminal in the above grammar describes how
to add predicate definitions directly into a formula. See the subsection
[Functions and predicates](#functions-and-predicates) for the
grammar definition of `predicate`, and
[Constant time constraints](#constant-time-constraints) for `time_constraint`.
In the REPL ([The Tau REPL](#the-tau-repl)) definitions
can be provided as explained in subsection
[Functions, predicates and input/output stream variables](#functions-predicates-and-inputoutput-stream-variables),
and a memory position such as `%1` stands for the formula stored there (see
[Memory related commands](#memory-related-commands)). A specification file
may also hold the parts `overflow on.` and `overflow off.` (see
[Typed widths: `overflow off`](#typed-widths-overflow-off)) and a
[rounding mode](#floating-point), as `rounding even.`.

The symbols used have the following meaning, where a formula is a `local_spec`:

| Symbol              | Meaning                                                 |
|---------------------|---------------------------------------------------------|
| `!`                 | negation of formula                                     |
| `&&`                | conjunction of formulas                                 |
| `^^`                | xor of formulas                                         |
| `\|\|`              | disjunction of formulas                                 |
| `<->`               | equivalence of formulas                                 |
| `<-`                | left-implication of formulas                            |
| `->`                | right-implication of formulas                           |
| `ex`                | existential quantification of one or more `variable`s   |
| `all`               | universal quantification of one or more `variable`s     |
| `... ? ... : ...`   | if ... then ... else ...                                |
| `=`                 | standard equality relation in BA or bitvectors          |
| `!=`                | standard inequality relation in BA or bitvectors        |
| `<`                 | standard less relation in BA or bitvectors              |
| `!<`                | standard not-less relation in BA or bitvectors          |
| `<=`                | standard less-equal relation in BA or bitvectors        |
| `!<=`               | standard not-less-equal relation in BA or bitvectors    |
| `>`                 | standard greater relation in BA or bitvectors           |
| `!>`                | standard not-greater relation in BA or bitvectors       |
| `>=`                | standard greater-equal relation in BA or bitvectors     |
| `!>=`               | standard not-greater-equal relation in BA or bitvectors |
| `... <= ... <= ...` | interval: the middle term lies between the outer two    |

On the numbers of a type the order is that of the type: unsigned on `bv[n]`,
signed on `int[n]`, the total order of IEEE 754 on `float[e,p]`, that of the
rationals on `qlt`. In a Boolean algebra such as `sbf`, `x <= y` is inclusion,
`x & y' = 0`, and two elements need not be ordered: `!(x < y)` does not give
`y <= x` there.

A quantifier can bind several variables at once, so `all x, y, z ...` is
shorthand for `all x all y all z ...`, and likewise for `ex`.

The colon of `A ? B : C` can touch the first name in C, even if a type
has that name too. After `type w = bv[2]`, `sat ex w:sbf (F ? T :w = 0)`
gives `T`. The last part asks whether the bound `w` is zero.

The precedence of the logical operators/quantifiers is as follows (from higher
precedence to lower):
`! ...`, `F ...`, `G ...`, `O ...`, `H ...` >
`... U ...`, `... R ...`, `... W ...`, `... S ...`, `... T ...` > `&&` > `^^` >
`||` > `<->` > `<-` > `->` >
`ex ... ...` > `all ... ...` > `... ? ... : ...` > and, loosest of all, the
semantic operators `- ...` > `... &&& ...` > `... ||| ...` (see
[Operator precedence](#operator-precedence)).

Using this notation, a slightly bigger example of a Tau spec would be

```
    G(o1[t] i1[t] = 0 && (i1[t] != 1 -> o1[t] != 0)) && F o1[t] = i1[t]'
```

which reads: at each point of time, the output should be disjoint from the input.
If the input is not 1, then the output is not zero. And, at least once during
execution, the output equals the complement of the input.


## **Full LTL operators**

Tau supports the standard LTL (Linear Temporal Logic) operators for full
reactive synthesis, extending the `G`/`F` safety fragment with
liveness and until-style operators.

### Grammar

The temporal alternatives of `local_spec` (see
[Tau specifications](#tau-specifications)):

```
local_spec => ...
            | "F" local_spec              -- eventually / finally, also `sometimes`, `<>`
            | "G" local_spec              -- globally, also `always`, `[]`
            | local_spec "U" local_spec   -- until, also `until`
            | local_spec "R" local_spec   -- release, also `release`
            | local_spec "W" local_spec   -- weak until, also `weak_until`
            | local_spec "S" local_spec   -- since (past LTL), also `since`
            | local_spec "T" local_spec   -- trigger (past LTL), also `trigger`
            | "O" local_spec              -- once (past LTL), also `once`
            | "H" local_spec              -- historically (past LTL), also `historically`
```

Each letter and its word spelling parse to the same operator: `F φ`,
`sometimes φ` and `<> φ` are one formula, as are `G φ`, `always φ` and
`[] φ`, and `φ U ψ` and `φ until ψ`.

`G` (globally) and `F` (eventually) are the primary temporal operators.  `U`, `R`,
`W` extend the language beyond the safety fragment.  `S` (since) and `T` (trigger)
are the past-LTL duals of `U` and `R` respectively. `O φ` (once: φ held at
some step up to now) and `H φ` (historically: φ held at every step up to now)
are the past duals of `F` and `G`, read as `true S φ` and `!(true S !φ)`; for
example `G(o1[t] = 1 -> once i1[t] = 1)` says that every grant `o1` follows a
request `i1`.
The [direct fixpoint route](#direct-fixpoint-route)
keeps a flag for each `S` and `T`. A formula it leaves is decided through
temporal testers (the ppLTLTT encoding) that carry each `S` and `T` to the
synthesis engine as a state proposition.
An operand of `S` or `T` may read the future, as in `O (F (i1[t] = 1))`; in a
formula that reads an input, the operator's value at a step then depends on
inputs not given yet. The flags of the route then say what the operator still
asks of the steps ahead, and a tester is an input the program does not see,
fixed by the tester's definition, so the verdict is exact:
`(o1[t] = 1) W (O (F (i1[t] = 1)))` is realizable (o1 = 1 forever meets it),
while `G([t > 0] -> ((o1[t] = 1) <-> O (F (i1[t] = 1))))` is not, since at
step 1 the program would have to know whether i1 is ever 1. Over finite
traces (`ltl-semantics finite`) a future operator in an operand of `S` or
`T` reads only the steps of the trace, as one outside them does:
`sat F(O(F(o2[t] = 1))) && G(o2[t] = 0)` is `F`, since the trace has no step
with `o2[t] = 1`. Identities
remove some of these operators before the testers: `φ S ψ` is ψ when ψ stays
true once true (`G χ`, `F χ` with such a χ, and their Boolean combinations),
`φ T ψ` is ψ when ψ held before whenever it holds (`F χ`, `G χ` with such a
χ, and their combinations), so `O (G χ)` is `G χ` and `H (F χ)` is `F χ` at
every step; at the root of the formula, where time starts, `φ S ψ`, `φ T ψ`,
`O ψ` and `H ψ` are ψ; and under a root-level `always`, `G(α -> O ψ)` is
`(!α) W ψ` and `G(α -> H ψ)` is `G((F α) -> ψ)`, when the always part reads
no lookback. A top-level conjunct `O ψ` (or `H ψ`, `φ S ψ`, `φ T ψ`) is a
statement about step 0, whatever stands beside it: `realizable always ([t > 0]
-> o1[t] = i1[t-1]) && o2[0] = 0 && o3[0] = 0 && O((o3[t] = 1) U (o2[t] =
1))` is `F`, since `O ψ` at step 0 is `ψ` there, and `o2` and `o3` are 0.
`run` executes a pure past formula with a lookback of its own as a safety
formula, with each `S` compiled to an auxiliary output stream.

The operators `X` (neXt) and `Y` (Yesterday) are *not* provided as explicit
keywords: they are subsumed by time-indexed stream variables.  `i1[t-1]`
refers to the previous input and `o1[t+1]` to the next output, so
`G(o1[t+1] = i1[t])` says that each next output copies the current input.  A
forward reference is rewritten into lookbacks when the formula is read: each
top-level clause is read k steps later, k its furthest forward reference, so
`G(o1[t+1] = i1[t])` is `G([t < 1] || o1[t] = i1[t-1])`: the time constraint
says where the statement starts. The time constraints written in the clause move
with it (`[t >= 2]` becomes `[t >= 3]`). In a formula that a command decides or
runs each `always` clause moves by its own forward references. Where that cannot
be, as beside a quantifier over a temporal operator, the top-level `always` clauses
move together by the furthest forward reference among them, and each still starts
at step 0 (see [Lookback initialization](#lookback-initialization)). So does a conjunct
with a statement that joins them from under `||`, `!` or `->`: in
`(G o1[t] = 0) && ((G o2[t+1] = 1) || (G o3[t+1] = 1))` the invariant on
`o1` holds from step 0. The rewrite keeps the meaning, also under `U`, `R`
and `W`: `(o1[t] = 0) U (o1[t+1] = 1)` is `(o1[t-1] = 0) U (o1[t] = 1)`
read from step 1, which is step 0 of the formula as written.
`G(o1[t+1] = 1)` asks `o1[t+1] = 1` at step 0 and later, so it constrains
`o1` from step 1 and leaves `o1[0]` free. In a clause with `S` or `T` each past operator keeps
to the steps it read before the rewrite: the steps the delay adds stand for
steps before step 0, where `S` finds no witness and `T` asks nothing, so
`G((o1[t+1] = 1) S (o2[t] = 1))` is `G((o1[t] = 1) S (o2[t-1] = 1 && [t >=
1]))` read from step 1. There is no implicit `always`. A top-level `since`
or `trigger` is asked at step 0. A forward shift moves that question to the
corresponding delayed step. For example,
`(o1[t+1] = 1) S (o2[t+1] = 1)` is `(o1[t] = 1) S (o2[t] = 1 && [t >= 1])`
read at step 1, which is step 0 of the formula as written. So
`valid ((o1[t] = 1) S (o2[t] = 1)) <-> always ((o1[t] = 1) S (o2[t] =
1))` is `F` (the left side speaks of step 0 only), with a warning that
suggests `always`. With `always` on both sides it is `T`. On finite traces
a forward reference stays in place. The [missing-step rules](#finite-traces-ltlf)
apply inside `S` and `T` too. A plain read past the end makes an atomic
relation (`=`, `<`, `>`) false and a starred one makes it true. `!=`, and `<=` and
`>=` on a total order, are negations of these, so there it is the other way round.
The semantics are those in force when a command takes the formula, not when
its line is read: a `set ltl-semantics` earlier on the same line applies,
and a definition is read under the semantics of the command that calls it.
So is a formula stored in the history as it was typed. A formula that calls a
definition is read with the call expanded, so the clause and the
definition move together. The same applies to the selected round of a
recurrence. A future operator that a plain definition brings in leaves the
conjuncts beside it as written, statements of their own. This also applies
in a specification read whole, such
as a file or a string given to the API.
The result of a command that rewrites a formula, such as `normalize` or `dnf`,
is the rewritten formula. A forward reference in the offsets of a recurrence
relation is refused.

Past LTL via lookback indices on streams (`i1[t-k]`, `o1[t-k]`) is the
preferred way to express history constraints.  The `S` and `T` operators provide
an alternative surface syntax. A decision remembers one bit for each `S`,
`ψ ∨ (φ ∧ the bit one step back)`, and reads `T` as the dual
`¬(¬φ S ¬ψ)`. On the `run` path of a pure past formula, each `S` is an
auxiliary output stream with that definition instead.

### Semantics

| Operator | Meaning |
|----------|---------|
| `F φ`   | φ holds now or at some later time step (eventually) |
| `G φ`   | φ holds now and at all later time steps (globally / always) |
| `φ U ψ` | φ holds continuously until ψ first holds (until) |
| `φ R ψ` | ψ holds until and including the first time φ holds, or forever if φ never holds (release) |
| `φ W ψ` | like `U` but ψ need never hold (weak until) |
| `φ S ψ` | φ has held since (some past time at which) ψ held (since — past dual of U) |
| `φ T ψ` | ψ has held since (some past time at which) φ held, or ψ has always held (trigger — past dual of R) |

Standard equivalences hold: `F φ ≡ T U φ`, `G φ ≡ ¬ F ¬ φ ≡ ⊥ R φ`,
`φ W ψ ≡ G φ ∨ (φ U ψ)`.  Past duals: `φ S ψ` is the since operator and
`φ T ψ` is its release-like dual.

A data quantifier (`all`, `ex`) binds one value for its whole scope, at
every step the temporal operators there read:
`G(all x:bv[8] (o1[t]:bv[8] = x))` asks one output equal to every value at
once, and `all x:bv[8] G(o1[t]:bv[8] = x)` is the same formula. A quantifier
moves under the temporal operator of its own kind, on every trace and for
every type:
`all x G φ` is `G all x φ` and `ex x F φ` is `F ex x φ`, where quantifier
elimination then decides it as any other. `all x F φ` and `ex x G φ` do not
exchange, since the value would then depend on the step. In the same way
`all` moves to the left of `U`, `W` and `S` and to the right of `R` and `T`,
and `ex` to the other side, when the operand it does not move to has no `x`:
`all x (φ U ψ)` is `(all x φ) U ψ`, and `ex x (φ U ψ)` is `φ U (ex x ψ)`.

No quantifier is left, for any type, when the formula says what the
value is at the step that chooses it. `ex x (x = {3}:bv[8] && G φ)` is `G φ` with 3 for
`x`, and so for every term that does not change in time, such as `o1[0]`. A
stream changes, so it cannot be put under the `G`; but where the `G` asks `x`
of a stream at every step, that stream keeps the value:
`G(ex x:sbf (x = o1[t]:sbf && G(o2[t]:sbf = x)))` is
`G(o1[t]:sbf = o2[t]:sbf && G(o2[t+1*]:sbf = o2[t]:sbf))`, so `o1` and `o2` are
one constant stream. `ex x:sbf G(o1[t]:sbf = x)`, a constant output, is
`G(o1[t+1*]:sbf = o1[t]:sbf)`, and `all x:sbf F(o1[t]:sbf != x)` is its negation.
While the stream keeps the value, every part of the formula that asks `x` from this
step on reads it off the stream: `all x:sbf ((G(i1[t]:sbf = x)) -> F(o1[t]:sbf = x))`
is `F(i1[t+1*]:sbf != i1[t]:sbf) || F(o1[t]:sbf = i1[t]:sbf)`. A `historically` names a
value as a `G` does, for the steps so far.

Several Boolean equations at the same step can fix a value together.
For example, `o1[t]:sbf <= x` and `x <= o1[t]:sbf` together fix `x`.
This also works entry by entry for a function.

Tau looks under each connective. `!`, `->`, `<-`, `<->`, `^^` and `? :` say it
as `&&` and `||` do, and `!F(o1[t]:sbf != x)` says that `o1` keeps `x`. Where the
formula has several cases and names the value in each, each case is asked for itself:
`all x:sbf ((G(o1[t]:sbf = x) || G(o3[t]:sbf = x)) -> G(o2[t]:sbf = x))` is one such
rule for `o1` and one for `o3`. A decision, a run and a normal form read the quantifier so. A formula typed alone,
`subst`, `inst`, `select`, `subformulas` and `whatis` keep it as you wrote it, so that a
stream is replaced in what you wrote:
`subst F(ex x:sbf G(o1[t]:sbf = x)) [o1[t]:sbf / o2[t]:sbf]` is
`F (ex b1 always o2[t]:sbf = b1)`.

Any other quantifier over a type with
finitely many values (`bv[n]`) is its expansion, the
conjunction (`all`) or disjunction (`ex`) of its scope at each value:
`all x:bv[1] F(o1[t]:bv[1] = x)` is
`F(o1[t]:bv[1] = 0) && F(o1[t]:bv[1] = 1)`, realizable, and
`F(all x:bv[8] G(o1[t]:bv[8] = x))` is unrealizable. A read beside the
quantifier keeps its step: in
`G(ex y:bv[1] (y = i1[t]:bv[1] && F(o1[t]:bv[1] = y)))` each request
`i1[t]` is read at the step that chooses `y`, and a later output answers it,
so the formula is realizable. The expansion holds one instance per value,
2^n for `bv[n]`, built one value at a time under the user's limits (see
[Time and memory limits](#time-and-memory-limits)), so a wide type can reach
a limit the user set. A quantifier over a type with infinitely many values
that none of this removes stays (see
[Known LTL limitations](#known-ltl-limitations)).

### Examples

```
# Output o1 must eventually be 0: realizable
realizable F (o1[t] = 0)

# Output o1 must stay 0 until input i1 is 1, and i1 must become 1:
# unrealizable, since the environment may keep i1 at 0 (W allows that)
realizable (o1[t] = 0) U (i1[t] = 1)

# Infinitely often the output must echo the input: realizable
realizable G (F (o1[t] = i1[t]))

# Release: i1[t] != 0 releases o1[t] = 0: realizable
realizable (i1[t] != 0) R (o1[t] = 0)
```

### Assume-guarantee specifications

A component that may rely on its environment is written as an implication,
`assumptions -> guarantees`, with each side a conjunction of temporal clauses
in parentheses. The system wins every play where an assumption fails, so it
may wait for the inputs before it settles which side it keeps:

```
# the environment never raises both requests; the arbiter answers each one
realizable (((G !(i1[t]:bv[1] = 1 && i2[t]:bv[1] = 1)))
  -> ((G (i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1))
      && (G (i2[t]:bv[1] = 1 -> o1[t]:bv[1] = 0))))

# requests come infinitely often; every request is granted eventually
realizable (((G (F i1[t]:bv[1] = 1)))
  -> ((G (i1[t]:bv[1] = 1 -> F o1[t]:bv[1] = 1))))
```

Both are realizable (the outer parentheses keep a formula open across its
lines in the REPL). The arbiter is realizable only with its assumption:
without it the environment raises both requests at once. `sat`,
`realizable` and `run` decide such an implication by the game, never one side
at a time. When the assumptions are what makes a specification unrealizable,
`explain` names the conjuncts that conflict.

### Compositional synthesis

With `ltl-compositional` on (`--ltl-compositional`, `set ltl-compositional
on`, `TAU_LTL_COMPOSITIONAL`), a conjunction whose parts share no output is
decided part by part, and `run` plays a strategy for each part. Two parts
may read the same inputs. The conjunction is realizable exactly when every
part is: each strategy reads the inputs and writes only its own outputs.

```
# two parts: o1 answers each i1; o2 = 1 with o3 = 0 recurs on its own
((G (i1[t]:bv[1] = 1 -> F o1[t]:bv[1] = 1))
  && (G (F (o2[t]:bv[1] = 1 && o3[t]:bv[1] = 0))))
```

Without the setting, `realizable` and `sat` still decide a formula that splits
this way part by part: one game over all the parts grows exponentially with
their number. `run` plays the parts of a formula that reads more than 8 stream
positions, each with its own data-game strategy (with a part that has none it
plays the whole), and a smaller formula as a whole. A formula that reads a stream
of type `qlt` is played by its parts whatever its size, since points that are never
compared can stand in very many orders. The check of a realizable
verdict runs that same program. Parts that share an
uninterpreted constant, a free variable or a named constant of a dense order
are kept together.

The threshold of 8 stream positions is fixed: no option sets it, since either
way the program meets the formula. Over finite traces
(`ltl-semantics finite`) the parts share the end of the trace, which the
system chooses once, so the conjunction is decided whole, with the setting
or without it.

The parts and the whole formula are two ways to the same verdict. When the
first way leaves the verdict undecided, the other one is tried, so the
setting changes only the order of the two and the time a verdict takes, not
the verdict. `run` follows the same order:
where the whole formula goes first and gives it no strategy, it plays the
parts, if each has a data-game strategy.

The conjuncts of an `always` clause are split too. In `run`, a part without
a temporal game operator, or without an output, joins another part, since the
data game plays only parts that have both.

An update of such a run revises only the parts that share an output with
it. The other parts keep their strategies and their states. `run` plays
every part with the data game, so a revised part that the data game does not
decide is not updated, and a program from `tau gen` solves each step. The
option is off by default, since the strategies of the parts can choose other
values than the strategy of the whole.

### Synthesis game semantics

Tau realizability is defined as a **two-player reactive synthesis game**:

- The **system** (synthesized program) controls all *output* streams (`o1`, `o2`, …).
- The **environment** (adversarial input) controls all *input* streams (`i1`, `i2`, …).
- At each time step, the environment provides inputs first; the system then produces outputs.
  The system may use any past inputs and outputs with lookback index `[t-k]`.

A formula `φ` is:
- **REALIZABLE** if `∃strategy. ∀env. φ` — the system has a winning strategy that satisfies `φ` for every possible input sequence.
- **UNREALIZABLE** if `∀strategy. ∃env. ¬φ` — no matter what the system does, the environment can always violate `φ`.

```
# REALIZABLE: system can always echo the input
realizable G (o1[t] = i1[t]).

# REALIZABLE: system can always output 1, whatever the input
realizable G (i1[t] = 1 -> o1[t] = 1).

# UNREALIZABLE: no output can satisfy both simultaneously
realizable G (o1[t] = 0) && G (o1[t] = 1).

# UNREALIZABLE: the output must predict the next input
realizable G (o1[t] = i1[t+1]).
```

Naming convention: `oN` (N = 1, 2, …) are output stream names; `iN` are input stream names.  The declaration of a stream decides whether it is system-controlled (output) or environment-controlled (input), whatever its name; a stream with no declaration takes its direction from its name: `this` and a name starting with a lower-case `i` are inputs, `u` and a name starting with a lower-case `o` are outputs, and any other undeclared name, such as `x1` or `O1`, is refused (see [Streams](#streams)).

Any other name can be used once it is declared, as `lamp:sbf := out console`. It
may start like an operator: where `Hot` is declared, `G Hot[t] = 1`, and `GHot[t] = 1`
too, reads the stream `Hot`, and `G H ot[t] = 1`, with a space after the `H`, is the
operator `H` over the stream `ot`. A name that a text declares or defines is that name
in the whole text: a file, or a line at the prompt, may read `Hot` above the line or the
command that declares it, and it is never `H ot`. The commands of a line still run one by
one, so there the declaration has to stand in an earlier command or in the same one.

#### Finite traces (LTLf)

`ltl-semantics finite` reads a temporal specification over finite traces, as
LTLf does, for `sat`, `unsat`, `valid`, `realizable` and `unrealizable`. The
system chooses the step at which the trace ends, so a specification is
realizable when the system can always reach a step where the trace read so
far meets it. The [direct fixpoint route](#direct-fixpoint-route) decides it
without `ltlsynt`: a hidden output holds up to the last step, and the temporal
operators read only the steps where it holds. For a formula the route leaves,
Spot's `ltlfilt --from-ltlf` gives the LTL formula ltlsynt decides in the same
way, with the output `__alive`; the constraints tau adds to the
propositional skeleton (between atoms, between the steps of a stream, the
testers of `S` and `T`) hold on every step.

A comparison reads values of the trace. Where a plain read lies past the end
of the trace (`i1[t+1]` at the last step, `o2[1]` on a trace of one step), an
atomic relation is false there, as with the strong next of LTL on finite
traces, and a comparison that abbreviates the negation of one is true.
`x != y` is `!(x = y)` in every type. On a total order (`bv`, `int`, `float`,
`qlt`) the atomic relations are `=` and `<`, and `x > y` is the
converse `y < x`; `x >= y` is `!(x < y)` and `x <= y` is `!(y < x)`, so both
are true where a value is missing, and `<` and `>=`, `>` and `<=`, `=` and
`!=` stay exact complements. In a Boolean algebra (`sbf`, `tau`, and
`qint`, whose `<=` is the inclusion of interval unions) every comparison is
an equation: `x <= y` is `x & y' = 0`, false where a value is
missing like `=`, `<`, `>` and `>=`, and only the forms written with `!`
are negations. So `<=` is strong in `sbf` (a lattice order) and weak in
`qlt` (a total order). A test of floating-point values, such as `flt(x, y)`
or `isnan(x)`, is an atomic relation too. What a function or an operator is applied
to counts as read by the comparison it stands in: `h(i1[t+1]) = 0` is false at the
last step for every `h`. A starred read is weak: `i1[t+1*]` or `o2[1*]` makes
the atomic relation true past the end and its negation false. Both rules apply
inside `S`, `T`, `once` and `historically`. For example, `G((o1[t+1] = 1) S (o2[t] = 1))`
asks `o2[t] = 1` at the last step, where `o1[t+1]` has no value. The direct
fixpoint route alone decides such a formula; without it (`ltl-fixpoint-route
off`, or a command that asks ltlsynt for an output) it is refused.

Every statement is asked from step 0 on, and a step before 0 is outside the
trace as a step after its end is. A plain read `x[t-k]` says that there is a
step `t-k` and compares its value, and a starred one, `x[t-k*]`, compares its
value if there is such a step:

- `o1[t-1] = 1` is `[t >= 1] && o1[t-1] = 1`, false at step 0,
- `o1[t-1] != 1` is its negation, `[t < 1] || o1[t-1] != 1`, true at step 0,
- `o1[t-1*] = 1` is `[t < 1] || o1[t-1] = 1`, true at step 0.

On a total order such as `bv` or `qlt`, `<=` and `>=` negate `>` and `<`.
At step 0 `o1[t-1] < 1` is false and `o1[t-1] >= 1` true.

The same holds for every operator, inside `S`, `T`, `once` and `historically`
too, and for a formula and its negation: on every trace exactly one of them
holds. So `sat always o1[t-1] = 1` is `F`, as no trace has a step before step 0.
Write `always ([t > 0] -> o1[t-1] = 1)` or `always o1[t-1*] = 1` for what is meant
from step 1 on. A warning names each plain read that is asked at a step where it
has no value and decides the answer there. A plain read and a starred read
in one comparison can disagree about a missing step. Write their order
[explicitly](#reads-before-step-0-and-the-explicit-command) when it matters.
`a <= b <= c` is the conjunction of its two comparisons. The command
[`explicit`](#reads-before-step-0-and-the-explicit-command) prints a formula with
these time constraints written out.

A constant of type tau is one value, whose specification is read over finite
traces too, wherever the constant stands. `{ G F o1[t]:sbf = 0 && G F o1[t] != 0 }:tau`
has a program over infinite traces and none over finite ones. So under
`finite` it is 0, and no stream can be equal to it and not 0:
`sat G (o2[t]:tau = { G F o1[t]:sbf = 0 && G F o1[t] != 0 }:tau && o2[t] != 0)`
is `F` (over infinite traces `T`).

In a constant, a relative read before 0 follows the finite-trace rule
above. A fixed negative index such as `i1[-1]` still names a value of
the past. Nobody knows it, and a constant is 0 only when it holds no program for any such
value. For example,
`realizable { always o2[t]:sbf = 1 && i1[-1]:sbf = 1 }:tau != 0`
gives `T`. Each statement starts at step 0, so `{ A }:tau & { B }:tau` is `{ A && B }:tau`. The complement
`{ F o1[t] = 0 || F o2[t-1] = 0 }:tau'` holds the programs that, on some input
sequence, keep `o1[t] != 0` from step 0 on and `o2[t] != 0` up to the last step but
one, and it is disjoint from `{ F o1[t] = 0 }:tau`. The symmetric difference
`x ^ y` is `(x & y') | (x' & y)`. Equality asks whether that set is empty.

```
# infinite: T, finite: F (both values would recur up to the last step)
sat (G(F(o1[t]:bv[1] = 0))) && (G(F(o1[t]:bv[1] = 1)))

# infinite: F, finite: T (at the last step both read o1)
valid (G(F(o1[t]:bv[1] = 1))) -> (F(G(o1[t]:bv[1] = 1)))

# F in both: at the last step the comparison reads i1 past the end
realizable G(o1[t]:bv[1] = i1[t+1]:bv[1])

# infinite: F, finite: T (the trace ends before an input must be predicted,
# and a starred read past the end leaves the comparison true)
realizable G(o1[t]:bv[1] = i1[t+1*]:bv[1])

# F in both: the witness has to be a step of the trace (over infinite traces
# the time constraint is needed: without it the read at step 0 is refused)
realizable F([t > 0] && i1[t-1]:bv[1] = 1)
```

Under finite semantics even a safety specification goes through the game,
since the system may end the trace after any step. A run, a self-check of a
verdict and `tau gen` follow a strategy over infinite traces, so `run` and
`gen` refuse a specification while `ltl-semantics` is `finite`, and a
realizable verdict is not self-checked.

A forward or fixed read is read for the semantics in force when the formula
is read, not when it is decided. Set `ltl-semantics` before the formula is
read: with `--ltl-semantics finite` (or `TAU_LTL_SEMANTICS`), or with `set
ltl-semantics finite` before the command, also earlier on the same line or
in the same `-e`, since a REPL command reads its formula when it runs. A
formula stored in the history, and the body of a definition,
are read again under the semantics of the command that uses them. A result in the
history stands for its text there: `n G(o1[t+1] = 1)` over infinite traces gives a
formula about the steps from 1 on, and that is what finite traces are asked about.
Type the formula itself again to ask it over them.
In a definition a `{ }:tau` constant keeps the semantics it was read under: after a
change of setting, the REPL refuses the definition
and asks for the line again. Register definitions given to the library
again after changing the setting.

`solve` and `lgrs` look for values and not for steps: each read of a stream is a
variable there, and `solve o1[t-1] = 1` answers `o1[t-1] := 1` under both
semantics.

A call without an index, `r(o1[t-1])`, asks for the fixed point of a
recurrence. Tau compares the rounds at all steps and all arguments.
A difference at step 0 alone counts. Then it puts the arguments of
the call into the selected round. A comparison reads an argument it
uses, even through a function or an operator. An unused argument
contributes no read.

For example, set `ltl-semantics finite` and enter these rules.

```
tau> r[0](x:sbf) := x = x
tau> r[n](x:sbf) := r[n-1](x)
```

| Command | Answer |
|---|---|
| `sat always r(o1[t+1]:sbf)` | `F` |
| `sat always r(o1[t+1*]:sbf)` | `T` |

The last step has no successor. The plain read makes the equality
false there and the starred read makes it true.

A repeated parameter in a head tests equality to choose a rule.
In `h[0](u, u, w)` this needs the first two arguments. Tau refuses
a possibly missing sample there, even a starred one. Put the test
in the body instead. The third argument can read another step.

#### Strategy verification

A machine from `ltlsynt` must win the data game on its own edges before
Tau plays it, even when the propositions are independent. This checks
that the system can keep moving for every input sequence. Checking that
the machine satisfies the temporal formula is a separate option.
Spot 2.16 to 2.16.3 can return a wrong strategy: for some formulas its
default construction answers REALIZABLE, which is right, with a strategy that
does not satisfy the formula. Tau runs no `ltlsynt` with that defect (see
the probes under [Realizability algorithm](#realizability-algorithm)). With
`ltl-verify-strategy true` Tau also checks each strategy against the formula
it asked for: no run of the strategy may violate it, and the strategy has a
move for every input. The optional check covers every path through the machine,
even transitions that the winning moves can avoid. Tau reads no acceptance
condition during execution, so the check uses the states and transitions Tau reads from
the strategy, written out with trivial acceptance (Spot alone would read
some HOA text differently, e.g. an edge inside a comment). **The check is off by default; turn it on where running a wrong
strategy is not acceptable.** For a formula `A -> (C1 && ... && Cm)` that
is, for each i, that no run of the strategy satisfies `A && !Ci`
(`ltlfilt` splits the formula, `ltl2tgba` translates each part and
`autfilt` intersects it with the strategy). This is the property
`ltlsynt --verify` checks, but it does not build the automaton of the whole
negated formula, which for a large one takes far longer than synthesis.

A strategy that fails is not used: ltlsynt is asked again with its other
constructions (`--algo=`: `acd`, `ps`, `ds`, `sd`, `lar.old`, `lar`), and the
first strategy that satisfies the formula is taken. If none passes, a
warning names the rejected constructions. A command that needs one of
these strategies refuses the formula. With the option off Tau relies on
`ltlsynt` for satisfaction of the formula. The data game of the formula
takes from ltlsynt only the game arena, which Tau solves. The optional self-check asks
for a program after the verdict. So `realizable G(F(o1[t]:bv[1] =
1))` with `ltl-fixpoint-route off`, whose formula ltlsynt alone then decides
with the check off, answers T from
the data game when every strategy of ltlsynt fails the check; the warning
still names the constructions rejected, and no refusal is printed.
For independent propositions like these, `run`, `gen` and `compile` also
try the exact abstraction first. If ltlsynt gives no checked strategy,
they can build the program from the data game's own strategy.
Should another construction (`sd` aside, which answers UNREALIZABLE for some
realizable formulas) answer UNREALIZABLE, the command ends with an internal
error. So does a check that cannot be made; a missing `ltlfilt`, `ltl2tgba` or `autfilt` is a configuration
error. A command that reaches its time or memory limit during the check
answers that limit. The report counts rejected strategies as
`ltlsynt_rejected_strategies`, and the further launches of ltlsynt as
`ltlsynt_relaunches`. The check is made once, when a strategy is
built, never while a specification runs; it costs about 20 ms per strategy
on small formulas. The counter-strategy of ltlsynt that `ltl-witness` prints
is not checked.

#### Strategy size

`ltl-minimize-strategy` merges the bisimilar states of each strategy ltlsynt
returns: two states are one when, for every valuation of the propositions,
they can move to the same states. The quotient plays exactly the runs of the
strategy it came from. ltlsynt already reduces its strategies by bisimulation
(`ltl-simplification bisim` or `bwoa`), so the option shrinks mainly the
strategies of `ltl-simplification no`.

`ltl-strategy-max-states n` asks for a strategy of at most `n` states, after
that minimisation. A larger strategy is asked again with `--simplify=bwoa-sat`,
unless `ltl-simplification` is already a SAT level, and the smaller is kept;
one still above the bound is used, with a warning.
The verdict never depends on the bound.

### Direct fixpoint route

`sat`, `unsat`, `valid`, `realizable`, `unrealizable`, `run` and `tau gen` first
take the **direct fixpoint route**: Tau builds the game between the system and its
inputs from the formula itself and solves it on the data by fixpoints. These
commands need no `ltlsynt` for the formulas the route takes. It is on by default
and needs no setting. Where this route supplies the strategy, `run` follows
it, including for plain `always` rules.

A formula reduces to that game directly when it is built, by any connectives, from
statements about what has happened up to the current step: that something holds
`always` (`G`), `sometimes` (`F`), again and again (`G F`), from some step on
(`F G`), `until` (`U`) or `release` (`R`, `weak_until` `W`) something else, or that
every request is followed by a grant (`G (r -> F g)`). What has happened can be told
with `since` (`S`), `trigger` (`T`), `once` (`O`) and `historically` (`H`), over
streams of every type. Invariants, goals and assumptions on the inputs (GR(1)) are
all of this kind.

For a formula that these rules do not cover, as some with an `until` on both
sides of another or a past operator over a future one, Tau can follow what the
formula still asks from step to step. That game can grow much larger. The LTL pipeline
with `ltlsynt` decides the formula where the direct route gives no answer, and first with `ltl-fixpoint-route off`.

With `set benchmarks true`, the setup report printed when a run ends
shows how Tau built the program. A run of several parts can have a game
for each part.

| What the report counts | Counters |
|---|---|
| Decisions made while reducing the formula by rules or by tracking what remains to be met | `ltl_reduction_rules`, `ltl_reduction_tracked` |
| The arena selected by the direct route, with the formula's own states, with flags stored as bits, or with the worst inputs | `ltl_game_own`, `ltl_game_bits`, `ltl_game_worst_inputs` |
| A stronger statement won or a weaker statement lost in place of the original game | `ltl_game_stronger`, `ltl_game_weaker` |
| Games that supplied moves on codes or on formula regions, including formulas that keep their quantifiers | `ltl_moves_codes`, `ltl_moves_formulas` |
| The order of the comparisons in the tables, as the formula reads them, with those of one part close together, or so with those that most parts read first | `ltl_order_as_read`, `ltl_order_by_parts`, `ltl_order_shared_first` |
| A stronger statement that ends every wait at once, won in place of a formula with many waits | `ltl_waits_end_at_once` |
| A rule whose steps do not depend on each other, played one step at a time or by its game | `ltl_steps_alone`, `ltl_steps_by_game` |

The moves can come from formula regions even when the codes decided the
game. A rule played one step at a time without a game has only its own count.

```
# every request is answered: T
realizable G (i1[t]:bv[1] = 1 -> F (o1[t]:bv[1] = 1))

# an assumption on the inputs, and a goal under it (GR(1)): T
realizable (G F (i1[t]:bv[1] = 1)) -> (G F (o1[t]:bv[1] = 1 && i1[t]:bv[1] = 1))

# the goal without the assumption: F
realizable G F (o1[t]:bv[1] = 1 && i1[t]:bv[1] = 1)

# two goals that no single step meets, each again and again: T
realizable (G F (o1[t]:sbf = 0)) && (G F (o1[t]:sbf = 1))

# a past operator over a future one: F
realizable G (o1[t]:bv[1] = 1 <-> O (i1[t]:bv[1] = 1 && F (i2[t]:bv[1] = 1)))

# a fixed step far ahead: T
realizable (G ([t = 1000000] <-> o1[t]:bv[1] = 1)) && (F (o1[t]:bv[1] = 1))

# a run plays the strategy of the same game
run 6 steps (o1[t]:bv[1] = 0) until (o1[t] = 1).
```

The formula is a fixpoint formula over the current step and a few flags: what a
past operator remembers, a goal already met, an `until` still open, the
recurring goal served next. Steps between two that the formula names, all read
alike, are one step that repeats, however many there are. That gives a parity
game, which the data game of step 4 of the [Realizability
algorithm](#realizability-algorithm) plays on the streams. A goal is met as soon
as the game allows, not put off.

Over [finite traces](#finite-traces-ltlf) the system also chooses when the
trace ends. For a verdict alone, if a short try of the game leaves it open,
Tau tries ending within one, two or three steps. A win at any of these
lengths suffices. Otherwise Tau can ask the LTL pipeline about the full
finite game. The direct game continues while the tools run.

The strategy of the winner is printed when you ask for it, as an automaton in the [HOA format](https://adl.github.io/hoaf/).
`ltl-export-strategy` prints a program of a realizable formula, with what each
proposition stands for in its `tau-atom:` headers. `ltl-witness` and
`explain` print the strategy with which the environment defeats every program of
an unrealizable one. The environment picks the inputs of a step before it sees
the outputs of that step, so its strategy reads `o1[t-1]` and earlier:

```tau
# the environment keeps i1 at 7, which no o1 exceeds
explain G (F (o1[t]:bv[3] > i1[t]:bv[3])).
# the environment lets i1 = 1 come exactly when o1[0] = 0 said that it does not
explain (o1[0]:bv[1] = 1) <-> F (i1[t+1]:bv[1] = 1).
```

At step 0 a read of the step before it can have any value. Over finite traces
the system also picks the end of the trace, with a hidden output `o__ltl_alive`
that is 1 at each step of the trace and 0 after it. A strategy that needs more than
finitely many values or states has no such automaton, and one over wide numbers can
have one that Tau does not build. A line printed in its place says that none was
found, and the verdict stands.

The parts of a formula that share no output are decided as games of their own
(over infinite traces). A run plays them so when `ltl-compositional` is on, when
the formula reads more than 8 stream positions, or when it reads a stream of type
`qlt`.

If the direct route gives no verdict, the usual fallback applies.
For example, the system can grant each request in turn, even if both
inputs stay at 1 forever.

```
# if a request recurs, its grant recurs, one grant at a time
realizable ((G F (i1[t]:bv[1] = 1)) -> (G F (o1[t]:bv[1] = 1))) && ((G F (i2[t]:bv[1] = 1)) -> (G F (o2[t]:bv[1] = 1))) && (G !(o1[t]:bv[1] = 1 && o2[t]:bv[1] = 1))
```

With `ltl-fixpoint-route` on, `realizable`, `sat` and `valid` can ask both the direct
game and the LTL pipeline. After a first round of work, the first
definite answer counts. On infinite traces the pipeline runs in a
child process beside a fresh game. If the two together reach the
memory limit, the game continues alone. There is no child on Windows
or in WebAssembly. Without `ltlsynt` the game decides alone. Both ways
give the same verdict. On finite traces `ltlsynt` can run beside the game.

A program that `run` or `gen` makes does not depend on which of the
two ends first. If a first round of the direct
game is unfinished, Tau can try the pipeline with a bound on the size
of the question and on the work of its data game. If that gives no
answer, Tau tries the direct game again without the first bound.

For a verdict and for a program alike, Tau does not ask the pipeline
on infinite traces for an update, a
bounded game, a given start or a start at a later step, with
`bv-solve-timeout` set or for a formula over `nlang`.
The [design notes](docs/design/fixpoint_route.md#why-it-is-done-this-way)
explain where either way can take longer.

The size of the game follows the formula, and deciding a temporal formula is
hard in the worst case. Where the game of a formula nested deep grows large,
Tau also tries simpler formulas, over infinite traces: a stronger one, such as
`G q` for `p R q`, that the system can win, or a weaker one, such as `F q` for
`p U q`, that it cannot. Each settles the answer, and a program for the
stronger one is a program for the formula. So is a program for the formula with an
input kept at the value that is the worst for the system, where there is one:
`G (i1[t] = 1 -> F (o1[t] = 1))` is won as `G F (o1[t] = 1)` is, whatever `i1` does.
`run` and `gen` look first for a program that follows the inputs and say
when they take one that does more than the formula asks. No size makes Tau
give up. Only the `time-limit` and `memory-limit` you set stop a command.

These go to the LTL pipeline of the next section, which runs `ltlsynt`:
- a formula with a temporal operator under a quantifier over data that Tau does
  not eliminate;
- a formula asked at the step of an update that reads an earlier step, by a
  fixed position or a past operator, whose value the run no longer gives;
- over finite traces, a comparison of constants of type `tau` under no temporal
  operator.

`set ltl-fixpoint-route off` (`--ltl-fixpoint-route off`,
`TAU_LTL_FIXPOINT_ROUTE=off`) sends every formula to the pipeline first so
the two routes can be compared. The pipeline still uses the direct game for
the program of plain `always` statements and for a clause of un-nested `always`
and `sometimes` statements. Over finite traces the pipeline refuses
a read ahead inside `S`, `T`, `once` or `historically`. The direct route
alone answers such questions.

### Realizability algorithm

This section is for the formulas that the [direct fixpoint
route](#direct-fixpoint-route) leaves.

Tau builds a propositional skeleton for the temporal operators. If there
are no data atoms, or each atom tests its own stream and can take either
truth value independently, Spot's `ltlsynt` can decide the skeleton directly.
Otherwise the **data game** decides the formula. A request for a strategy
from `ltlsynt` (`ltl-export-strategy`, `ltl-export-strategy-file`,
`ltl-witness` or `explain`) can still cause that call before the game.
Its result does not decide a formula with dependent comparisons.

1. **Data atoms** — the propositions of the skeleton — are extracted from the
   formula. What one stands for is the option `ltl-propositions`:
   - `hybrid` (the default): a **data subformula**, a largest subformula over
     stream variables without a temporal operator, such as the whole body of
     `G(F(o1[t] = 1 || i1[t] = 0))`. A data subformula one of whose comparisons,
     or its negation, is a comparison of another proposition is split into
     its comparisons: in `G(o1[t] != 1 || o2[t] != 1) && G F(o1[t] = 1)` the
     exclusion splits into `o1[t] != 1` and `o2[t] != 1`, the first the
     negation of the goal `o1[t] = 1`. Comparisons of one term with
     constants are matched by what they mean in the term's algebra: over
     `bv[1]`, `o1[t] = 0` is the negation of `o1[t] = 1` too.
   - `subformulas`: every data subformula, never split.
   - `atoms`: every comparison over a stream.

   A comparison that reads fixed steps only, such as `o1[2] = 0`, is a proposition
   of its own; the rules beside it in an `always` are one data subformula together,
   in whatever way parentheses group them.

   One proposition per data subformula gives `ltlsynt` fewer propositions.
   Splitting keeps a comparison visible when another part reads it too.

   Under every value of the option, a data quantifier `ex` or `all` over
   streams that the normalizer keeps, with no temporal operator in its
   scope, is one proposition whole, its quantifier kept inside, when its
   streams and variables are all bitvectors (`bv[1]` among them): in
   `F(all x:bv[8] (o1[t]:bv[8] * x = i1[t]:bv[8] * x))` the proposition is
   the whole quantifier. Such a proposition is never split. The data game
   (step 4) reads it on the bits of its values, those of `x` among them, and,
   where that takes too much room, on formulas that keep their quantifiers.
2. Each data atom is replaced by a propositional variable `d_i`; the result is a
   pure-propositional LTL skeleton φ*(d₀, …, d_{K-1}). The atoms of one type
   over the same streams that equal or complement one another share one
   variable, each read as it or its negation: over `bv[1]`, `x = 0` and
   `x != 1` are `¬d_i` for the `d_i` of `x = 1`. With the direct fixpoint
   route off, the trace of the `ltl`
   command names these variables `p0`, `p1`, …, over `qlt` as over every
   other type.
3. `qlt` takes the same steps as every other algebra: its data game decides
   over the order types of the window. The deprecated `ltl-alg` values `A`,
   `B` and `D` take them unchanged.
4. For the **data game**, `ltlsynt --print-game-hoa` prints the parity
   game of the skeleton from step 2 (`--algo=acd`, or `--algo=ps`, then `--algo=ds`, when
   that construction fails or gives a condition that is no parity
   condition; a parity condition by another name, such as `Rabin 1` or
   `Streett 1`, is read as one), and that game is played on the data: at every step the
   environment picks the inputs after the history is fixed, the system
   then picks the outputs, and each atom of a move is read on those
   values. The winning regions are sets of histories (the last values of
   every stream) computed with Zielonka's algorithm. When every stream has
   a two-valued type (`bv[1]`), is read only through equalities with
   streams of its type, `0` and `1` (in a type with enough elements, such
   as the default type; a smaller one takes the codes below), possibly with
   a complement on one side
   (`x = y'`, read on the pairs `{v, v'}` of a Boolean algebra), or has a
   type of at most 16 values (`bv[2]` .. `bv[4]`, read in any way, with
   arithmetic too), has a bitvector type of at most 16 bits (`bv[5]` ..
   `bv[16]`, `int[n]` as `bv[n]` and a floating-point type of `n` bits as
   well, each value its bits, and the comparisons, bitwise operators, `+`,
   `-`, shifts, `min`, `max` and, while they stay small, `*`, `/`, `%` and
   every floating-point operation circuits over them, and a quantifier inside a
   proposition ranges over the bits of its variable), has such a type of up to 64
   bits whose values are only compared with each other by `=` and `!=` and with
   constants (`o1[t]:bv[24] = i1[t-1]`, `i1[t]:bv[24] > {1000}`), or has a dense
   order (`qlt`) read through `=`, `!=`, `<`,
   `<=`, `>` and `>=` (each history then only matters up to its *order
   type*, how its values and the constants of the formula compare, of
   which there are finitely many; values that no chain of comparisons
   ties are not compared, so streams of their own add up and do not
   multiply; a stream of a dense order takes these
   codes even when only equalities read it, since the order has no
   element for the codes of `0` and `1` to stand for), or, whatever its
   type, is read alone at one step back against constants by at most four
   distinct comparisons, a quantifier around some counting as one
   (`o2[t]:sbf = {X}:sbf`: a code stands for one
   satisfiable valuation of those comparisons, its *class*, and an output
   takes any value of its class. A comparison can read a constant of the
   specification. For example, `o1[t]:sbf & <:c>:sbf != 0` is possible
   exactly when `<:c>:sbf != 0`, a condition fixed for the whole play.
   In `o1[t]:tau & { G(i1[t]:sbf & <:c>:sbf = 0) }:tau != 0` the constant
   belongs to the block. The comparison is possible with `o1[t] = 1`,
   since an inner program can choose 0), or has an atomless type (`sbf`, `qint`, `hsb`, `tau`) read through
   comparisons of terms (`o1[t] = o1[t-1] | i1[t]`, `o1[t] & i1[t] != 0`),
   where at most 8 values are read together (a code then says which cells of
   the Venn diagram of those values are empty), a region is a BDD over codes of those
   values; otherwise, or when the codes take more than 1024 BDD variables,
   or when the nodes the regions still need outgrow its node limit (nodes
   no region needs any more are freed as the table fills), a region is a
   formula whose quantifiers the normalizer eliminates. The game is played
   on codes first and, when they leave it undecided, on formulas.
   If formula regions leave the game open, Tau rebuilds the codes without
   the initial bounds. The game of a program (`tau gen` and `tau compile`)
   can use this larger table immediately. Within the command limits, a
   bitvector of up to 64 bits takes its bits, a constant of any width is
   read bit by bit, up to 16 sets are read together, a class code tells apart any number of comparisons,
   and every comparison is tabulated or blasted however many values it
   reads.

   Which code a type takes is asked of the solver before the game: whether
   the type has a third element; whether it has as many values apart from
   `0` and `1` (and, where a complement reads it, apart from each other's
   complements) as the window holds of it; whether its constants `0`, `1`,
   `2`, ... name all its elements, up to 16 of them (a decided
   answer is kept for the type until `reset`, a change of the options of any
   algebra or a change of the options of the LTL synthesis that steer the
   solver's answers, such as `ltl-synth-algo`, `ltl-decompose` and
   `ltl-propositions`; an answer the solver leaves open is not kept);
   for a class code, which of the valuations of its comparisons, up to 16,
   are satisfiable; and the truth of a comparison the circuits do not
   encode at each combination of the values it reads. A question the
   solver leaves open is never read as an answer: the type takes the next
   kind of code, or the game is played on formulas.

   When the formula regions leave the game undecided (a quantifier stays,
   say), some stream is of a bitvector type (the widths may differ), and
   no atom reads an uninterpreted constant, the game is played once more
   on formulas that keep their quantifiers, each region decided whole on
   the bits of its values or by the solver, within the limits of the
   command. Such a region is never normalized or simplified, so its
   formula can grow with every round of a fixpoint. Streams of other
   types may sit beside the bitvectors when no comparison reads both:
   each question is then split, every quantifier pushed into the parts
   over its own types, the parts over bitvectors decided whole as above
   and the others by the normalizer, and such a game gives no strategy to
   play. When every stream is a bitvector, `run` plays such a
   game online: each step's outputs are a model the solver gives of the
   region's closed question, decided against the region again before they
   are played. The steps before step 0
   are played like any other step, their inputs by the environment and
   their outputs by the system. The game is undecided only when a
   quantifier of a region cannot be eliminated, or a question about the
   regions gets no answer: whether a region is empty, whether the steps
   before step 0 reach it, or whether some value of the uninterpreted
   constants wins a game over class codes that read them. If the game
   gives no verdict, Tau reports `UNKNOWN` or the specific error that
   prevented a decision. A usable arena needs a parity acceptance
   condition and alternating moves of the two players.

   No fixpoint of the game has a cap on its rounds: only the time and
   memory limits of the command end one early, and every fixpoint ends.
   Whether a region grows in a round is decided on the values, not read
   off the text of its formula, so each round either grows a region as a
   set of histories or ends the fixpoint, and over the last values of
   every stream and the constants of the formula there are finitely many
   such sets. A bitvector type is finite; `sbf`, `tau`, `qint` and `hsb`
   are atomless Boolean algebras, where such a set is a Boolean combination
   of equations whose coefficients lie in the finite algebra the constants
   generate; `qlt` is a dense order with no operations, where it is a union
   of order types among the constants; and atoms mix types only through
   casts between bitvector widths, which are all finite. Only `nlang`,
   whose oracle need not answer as one algebra, has no such bound. A chain
   of regions can still be long: where the environment can lower a
   bitvector input by one at each step, a region grows by one value per
   round, so a stream of n bits can take 2^n rounds.

**Execution (`run`)** needs a strategy. A verdict alone cannot supply
one. See [Direct fixpoint route](#direct-fixpoint-route) for how Tau
chooses the program. When the data game decides it, Zielonka's algorithm also yields a
winning strategy of the system there: in an attractor, each history takes a
move into the part attracted before it, so the distance to the goal
decreases; in the vertices of the highest odd priority it takes any move
that stays in the part the system wins; elsewhere the strategies of the
smaller games solved on the way apply. The strategy remembers the game
vertex and reads the last values of every stream. At each step it follows
the edge the inputs take, asks the solver for outputs within the move of
the vertex reached (a value no stream holds when its code says so), and
follows the edge those outputs take. The values before step 0 are its own:
every input 0 and outputs for which the start is won. A strategy of the game
on codes is also a finite Mealy machine over atoms that compare the current
values with 0, 1, the elements of their type, the classes of a class code
and the last values of the streams: a state is a game vertex with what the last values hold for the
steps to come, and the machine is minimized. On codes of values and
equalities, a state holds the pattern of equalities among the last values.
On the bits of a bitvector wider than 4 bits, it holds the bits a later step
reads, a step reads an input bit by bit (`(i1[t] & {4}) != 0`), only as far as
its move depends on the bits, and an output is a value of its type. On the
order types of `qlt` values, it holds how the last values and the constants
compare that the specification ties by comparisons, a step places an input among them (`i1[t] < o1[t-1]`,
`{1}:qlt < i1[t]`, `i1[t] = {0}:qlt`), and an output is the point it equals
or lies strictly between its neighbours below and above. A machine is built
only within 4096 states and 65536 edges (a program's strategy, for `tau gen`
and `tau compile`, has no such bound); past them, or for a strategy of the
game over formulas, the run plays the game's moves directly. The run plays that machine, which
the Mealy introspection (the cached solution, its current state) shows, and
a step reads only the inputs its move depends on. A strategy over formulas
reads an input at a step only when the edge labels of its vertex or the
moves it can take there name it, or when a later step can look back at it.
A negative index in a value written into the rule for `u` can require an
input even when the strategy itself needs none.

A revision starts the game of each candidate from the steps already
played. A goal can use those steps. After `o1 = 1` the update
`(F (o1[t] != o1[t-1])) && G (o1[t] = 0)` meets its goal at its first
step. A later update need not meet it again. A loss in a game that
requires predicting future inputs rules out only that strategy.
If no candidate wins, the update is refused; if a required decision fails, it
is `failed`. See [Pointwise revision details](#pointwise-revision-details)
for missing reads and the order in which goals give way.

With independent propositions, or when the formula's game gives no
moves, `run` can ask `ltlsynt` for a Mealy machine. Tau plays a data game
on its edges. Each step reads the inputs, then chooses outputs and a
successor. A step that matches no edge loses. Only winning moves give a
strategy to execute and add 1 to `ltl_abstraction_strategy` in the setup
report. A loss rules out that machine alone, and Tau goes on with the
game of the formula where it has not played it yet.

The LTL formulas that the direct fixpoint route
leaves (see [Direct fixpoint route](#direct-fixpoint-route)) need the
external tool `ltlsynt` (part of Spot ≥ 2.16). Tau looks for it in the `spot-bin` directory, then in
the Spot folder of an installed package, which ships its own copy, then on the
`PATH`. The first one found is used, so the packaged `ltlsynt` is used even
when another one is on the `PATH`, and `spot-bin` names a different one.

The packaged `ltlsynt` is Spot 2.16.3 with six fixes that the Spot release
does not have. Without them, `ltlsynt` returns for some formulas a strategy
that breaks the formula (a defect of `to_parity()`, which its default
construction uses), so a `run` that plays this strategy violates its
specification; it answers `UNREALIZABLE` for some realizable formulas (defects
of its on-the-fly construction for obligations and of its decomposition of a
formula), and under Moore semantics `REALIZABLE` for some unrealizable ones
(a defect of its direct strategy). The other two fixes are for faults that Tau
also keeps clear of by the way it calls `ltlsynt`. An `ltlsynt` of Spot 2.16 to 2.16.3 from
another source has these defects. A build from source keeps an `ltlsynt` of
the `PATH` only when it is Spot 2.16 or later and passes a probe of each of
the first four; otherwise configure builds the patched Spot 2.16.3 and the build uses
it through `spot-bin`. Tau runs the same probes on the `ltlsynt` it finds
before it uses a verdict of it, once per file that passes them (again when
the file changes), and runs no
`ltlsynt` that fails one: the command then ends with a configuration error
that names the file and the probe it failed, and the next call probes the
file again. Set `spot-bin` to the folder of a patched Spot,
such as the one of the package.

An `ltlsynt` that gives no verdict, or a strategy tau cannot read, ends the
command with an internal error, never with UNKNOWN; a missing `ltlsynt` is a
configuration error.

#### Synthesis algorithms

All algebras use the same procedure. For `qlt` the codes are order types
of the values in the window among the constants. The option `ltl-alg`
(`TAU_LTL_ALG`) is deprecated. Setting `A`, `B` or `D` prints a one-time
warning and leaves the procedure unchanged.

**Long lists of propositions**: `ltlsynt` is told its inputs and outputs on
its command line, whose length a system limits. When the
names of the propositions do not fit, Tau gives them short names (`i<k>`
for an input, `o<k>` for an output, `u<k>` for an input the strategy does
not see) in the formula and the lists, and the strategy, game or circuit
it gets back carries the names the specification has, so that inputs and
outputs are never exchanged. A call ends in an error only when even the shorter of the two short lists takes more
than a command line, which is some twenty thousand propositions of each
kind.

**Time and memory of synthesis**: `ltlsynt` and the data game run until they
end, unless the command has a limit (see
[Time and memory limits](#time-and-memory-limits)). A command that reaches
its limit answers which limit it reached, never UNKNOWN:

```bash
tau --time-limit 120 -e "realizable G (F (o1[t] = i1[t]))."
```

**LTL synthesis options.** Each row is an option of the options repository
(see [Options and the environment](#options-and-the-environment)):

| Option | Default | Description |
|--------|---------|-------------|
| `ltl-alg` | `auto` (the default abstraction and the data game) | Deprecated. `A`, `B` and `D` print a one-time warning, have no effect and route as `auto`. Any other word is an error. |
| `ltl-refinement-rounds` | 0 | Kept for compatibility. Has no effect. |
| `ltl-self-check-steps` | 0 (off) | Steps to play on generated inputs to check a realizable verdict. Set with `--ltl-self-check-steps N`, `set ltl-self-check-steps N` or `TAU_LTL_SELF_CHECK_STEPS`. The check skips the whole formula with a warning if the maximum lookback is at least N. For `sat F([t >= 800] && o1[t-800]:bv[1] = 1)` use `set ltl-self-check-steps 801`. See [REPL options](#repl-options) for what the check covers. |
| `ltl-compositional` | off | Decide and run the parts of a conjunction that share no output each for itself (see [Compositional synthesis](#compositional-synthesis)). Without it, `realizable` and `sat` still decide part by part, and `run` plays the parts of a conjunction that reads more than 8 stream positions or a stream of type `qlt`. |
| `overflow-warnings` | on | Warn after a realizability check where a run reaches an operation without an exact value (see [Overflow warnings](#overflow-warnings)). |
| `ltl-window-max-paths` | 0 | Kept for compatibility. Has no effect. |
| `program-set-max-disjuncts` | 64 | Most intersections a union is distributed into, each decided by itself. Past it a specification is decided as one, and a term of type tau is asked one choice of its sets after the other. 0 never splits. See [Program-level combination of specifications](#program-level-combination-of-specifications). |
| `max-consistency-subsets` | 0 | Kept for compatibility. Has no effect. |
| `max-cover-products` | 0 | Kept for compatibility. Has no effect. |
| `ltl-max-observations` | 0 | Kept for compatibility. Has no effect. |
| `ltl-mealy-max-states` | 0 | No effect: the Mealy view of a program's strategy (`tau gen` / `tau compile`) is not bounded; only the time or memory limit stops it. |
| `ltl-mealy-max-edges` | 0 | No effect, as `ltl-mealy-max-states`. |
| `ltl-witness` | off | On UNREALIZABLE, print a strategy of the environment that defeats every program (HOA) to stderr, after what each of its propositions stands for. A specification with no model prints `any inputs`. When the environment's strategy is no finite automaton, a `none:` line gives the reason instead. The [LTL pipeline](#realizability-algorithm) prints one only when the verdict comes from `ltlsynt`, on the propositional abstraction, and only once the verdict is UNREALIZABLE; an UNKNOWN verdict whose abstraction had one prints a single `none:` line. |
| `ltl-export-strategy` | _empty_ | `hoa` prints the winning-strategy HOA to stderr. `dot` prints it in Graphviz dot. Any other word is an error. |
| `ltl-export-strategy-file` | _empty_ | A path. tau also writes the HOA strategy to that file on success, after the self-check of the verdict. A verdict that rests on several strategies (the parts of a conjunction decided part by part) writes them all, as one HOA stream. |
| `spot-bin` | _empty_ | A directory searched for `ltlsynt`, `autfilt`, `ltlfilt` and `ltl2tgba` before the Spot folder of an installed package and the `PATH`. |
| `ltl-simplification` | _ltlsynt default_ | Given to `ltlsynt --simplify=`: `no`, `bisim`, `bwoa`, `sat`, `bisim-sat` or `bwoa-sat` (`none` is read as `no`). Any other word is an error. The SAT levels minimise the strategy ltlsynt found; they do not search for the smallest strategy. Spot 2.16 ends every SAT level with exit code 2 after a warning about unused internal options; tau then reads the verdict ltlsynt printed before it. |
| `ltl-synth-algo` | _ltlsynt default_ | Given to `ltlsynt --algo=` when ltlsynt decides a verdict: `ds`, `ps`, `lar`, `lar.old` or `acd`. The parity game of the data game is asked with it first, then with `acd`, `ps` and `ds`; a construction that fails leaves the game to the next, and its error is a warning once one gives the game. `sd` is asked as `acd`, with a warning: with it, Spot 2.16.3 answers UNREALIZABLE for some realizable formulas, and builds for them a game the environment wins. It chooses how a verdict is found, never the verdict: when the construction gives up on a formula because it needs more acceptance sets than Spot allows, the next one answers (`acd`, then `ps`, then `ds`), with a warning. When every construction gives up, the command fails with an error that says so: the number of acceptance sets is fixed when Spot is built (its `--enable-max-accsets`, 32 by default), and a Spot built with the patches of the Tau package and a larger `--enable-max-accsets`, given as `spot-bin`, may decide the formula. Any other word is an error. |
| `ltl-decompose` | _ltlsynt default_ | Given to `ltlsynt --decompose=` when ltlsynt decides a verdict: `yes` or `no` (`none` is read as `no`). With `no`, when every construction gives up on the formula for want of acceptance sets, each is asked again with the decomposition on, which solves the parts of the formula that share no output one by one; the verdict is then that of the decomposed call, with a warning. The parity game of the data game is never decomposed. Any other word is an error. |
| `ltl-minimize-strategy` | false | Merge the bisimilar states of each strategy ltlsynt returns (see [Strategy size](#strategy-size)). |
| `ltl-verify-strategy` | false | Check each strategy ltlsynt returns against its formula; one that does not satisfy it is asked again with the other constructions of ltlsynt, and when none gives one that does, a warning names the constructions rejected and the command, which needs the strategy, refuses the formula, never with UNKNOWN, unless the data game decides it with a strategy of its own (see [Strategy verification](#strategy-verification)). |
| `ltl-strategy-max-states` | 0 | Most states of a strategy, after `ltl-minimize-strategy`. Above it ltlsynt is asked again with `--simplify=bwoa-sat` (unless `ltl-simplification` is a SAT level), and a strategy still above it is used, with a warning; the verdict never depends on it (0 = no bound). |
| `ltl-max-game-aps` | 30 | No effect: the product game it capped is removed (at most 30, 0 = 30). |
| `ltl-fixed-step-split-max-bits` | 2 | Over finite traces only: the widest bitvector whose later fixed step, compared with step `t` inside `S` or `T`, is split into its values; each bit doubles the cases, and a wider one, or one of any other type, reads a held copy there. Over infinite traces such a fixed step always reads a held copy, and the option has no effect (0 = never split, at most 16; a larger value is an error). |
| `ltl-semantics` | `infinite` | `infinite` or `finite`: read a temporal specification over infinite traces, or over the finite traces of LTLf, whose end the system chooses (see [Finite traces (LTLf)](#finite-traces-ltlf)). Any other word is an error. |
| `ltl-propositions` | `hybrid` | `atoms`, `subformulas` or `hybrid`: what one proposition of the LTL skeleton stands for, a comparison over a stream, a data subformula, or a data subformula split into its comparisons when one of them, or its negation, is a comparison of another proposition (see [Realizability algorithm](#realizability-algorithm)). Any other word is an error. |
| `ltl-safety-route` | `fixpoints` | `fixpoints` or `game`: how `sat` decides a formula the safety pipeline can take (no temporal operator beyond un-nested `always` and `sometimes`), where `ltl-fixpoint-route` leaves it. `fixpoints`: each path of the normalized formula by the game of the direct fixpoint reduction; `game`: by the game of ltlsynt, as every other temporal formula, the paths deciding only a formula without streams (needs ltlsynt; without it the paths decide). Any other word is an error. |
| `ltl-fixpoint-route` | true | Decide and run a temporal formula by the game of its direct fixpoint reduction where it has one, without needing `ltlsynt`. Off, the LTL pipeline goes first. It still uses the game for a clause of un-nested `always` and `sometimes` statements and for the program of plain `always` statements (see [Direct fixpoint route](#direct-fixpoint-route)). |
| `ltl-falling-quantity` | false | End the game of a quantity that only falls or only grows, such as `o1[t] < o1[t-1]`, in one step instead of one for each of its values. |
| `program-set-route` | `streams` | `streams`, `runs` or `both`: how an expression over values of type `tau` is found empty or not. `streams`: by one specification with hidden streams that predict the inputs a complement is broken on, or as with `runs` where only `ltlsynt` could decide that specification; `runs`: by one game on the runs of its specifications, without hidden streams and without `ltlsynt`, the other way deciding what it leaves open; `both`: each way, a difference being an internal error (see [Program-level combination of specifications](#program-level-combination-of-specifications)). |
| `compile-max-table-edges` | 400 | Edges of a Mealy view `tau gen` / `tau compile` carries as a table, and of a `--machine` table. Zero disables tables. If `run` builds no program, a positive limit allows a larger machine from the verdict game. |
| `compile-build-timeout` | 0 | No effect: the cmake build of `tau compile` has no timeout of its own; only the `time-limit` or `memory-limit` of the command stops it. On Linux and macOS the whole build is stopped then. On Windows only the cmake process `tau compile` started is stopped, and the compilers it launched can run to their end. |

### Time and memory limits

Two options bound a whole command, `time-limit` and `memory-limit`, and
`update-time-limit` bounds one update of a run:

| Option | Default | Meaning |
|--------|---------|---------|
| `time-limit` | 0 | Seconds a command may take (0 = no limit; at most 31622400, a year of 366 days). |
| `update-time-limit` | 0 | Seconds an update of a run may take; one that takes longer is refused (0 = no limit). |
| `memory-limit` | 0 | Megabytes a command may add to what tau holds when it starts, the programs it starts counted whole (0 = no limit; at most 1073741824). |

A command that reaches a limit stops and answers `time limit reached` or
`memory limit reached`, as an error, in place of its answer, with the option
and its value: `time limit reached (time-limit, 3 s)`. These two limits never
make a command answer UNKNOWN, and they never end tau: the session goes on. Two
more options bound a single question inside a command: `bv-solve-timeout` one
question about bitvectors, and `normalize-timeout` one quantifier elimination,
which can leave the command with UNKNOWN. After a limit the
caches the interrupted command filled are emptied once, in the REPL after
its answer is written: at the memory limit at once, at the time limit before the
next line is run. A tau in which a
command reached a limit ends without destroying the store it built, so that
it ends as soon as its output is written. A failed allocation counts
as reaching the memory limit; with no limit set the command answers
`the machine ran out of memory` instead, since no limit was reached. The
memory limit bounds what a command adds, not what tau holds: tau does not give back all the
memory a command took, and a limit on the whole would refuse every later
command. So over a session tau may come to hold more than the limit, each
command adding at most the limit to it.

A command is:

- a REPL command, the writing of its answer included: the text of a large
  constant can be far longer than what tau holds for it. `get`, `set`, `help`,
  `version`, `enable`, `disable`, `toggle`, `reset`, `clear`, `quit`, `stop`
  and `memory` are not bounded;
- a step of `run`, the writing of its outputs, an update of the
  specification it makes, and the setup before its first step. The time a
  step waits for input does not count. A step that a limit stops is not
  taken, and an update that a limit stops is not applied: the run is where it
  was, and through the API it can go on, as told below;
- a call of the C++ API or of the bindings;
- `tau gen` or `tau compile` of one spec.

The time counts from the start of the command. A program the command starts
(`ltlsynt`, `autfilt`, the cmake build of `tau compile`, a process that
decides a bitvector question) gets what is left of it, and all the memory
that program holds counts in what the command adds, measured every 50 ms.
The programs it starts in turn, such as the compilers of the build, are not
counted. tau checks the limits as the work goes, not by a limit of the
operating system, and measures the memory of the process at most every
20 ms:

| Platform | Memory of tau | Memory of a program it starts |
|----------|---------------|-------------------------------|
| Linux | resident pages no file backs (`/proc/self/statm`) | the same; for a forked process of tau, the pages it wrote and does not share (`/proc/PID/smaps_rollup`) |
| macOS | physical footprint (`task_info`) | physical footprint (`proc_pid_rusage`) |
| Windows | private bytes (`GetProcessMemoryInfo`) | private bytes |
| WebAssembly | bytes allocated on the heap (`mallinfo`) | no programs |
| Any other | the tables tau sizes itself alone | not measured |

On every platform the tables tau sizes itself, the BDDs and the tree store,
are counted as they grow, and what a command adds is never less than what it
adds to them. The tree store has no limit of its own: a run sweeps the trees
no live value holds once the store takes three quarters of `memory-limit`,
whatever the gc knobs say, and a command that reaches the limit all the same
answers `memory limit reached`. When a data game decides a verdict, its BDD over codes holds
at most 8,388,608 nodes over at most 1024 variables, and its codes
tabulate at most 4096 value combinations for one comparison that they do not
read bit by bit; past any of
these the game is played
on formulas instead, a change of route that never ends the game: when the
formulas leave it open, its codes are built again with none of these
bounds, and only the limits end them. The
strategy of a decided game is built after its verdict, on the same table:
moves that do not fit it are read on the formulas, then on the formulas that
keep their quantifiers where bitvectors give their moves, then on the codes
built again with none of these bounds. Setting a memory limit leaves the
sizes of the tables and the order of these attempts unchanged. Reaching
it, even while building the moves, ends the command with
`memory limit reached`. The game
a program plays (`compile`) has no such bound: only the limits end it. Under
either limit every bitvector question cvc5 decides runs in a process of its
own, so that the limit can stop it, where tau can start one (not in
WebAssembly, nor from the library or the bindings on Windows); a question
with neither quantifiers nor products can take as long as any. cvc5 in tau's own process cannot be stopped: a question
it decides there, and the model of a satisfiable one (solved again in tau's
process once its own process has answered), are checked against the limits
only when it answers.

The time of a command counts from when tau starts to read it. The REPL reads
a whole line, such as `set time-limit 1. solve ...`, before any of its
commands runs, and each command counts a share of that reading in
proportion to the length of its text: no command counts the reading of
another's text, and a limit set on the line bounds the commands after it,
their reading included. A command whose share alone reaches its time limit
answers `time limit reached` without starting. The parser stops reading a
line once that reading alone has taken the time limit in force when it
started: the line answers `time limit reached`, and none of its commands
runs. The same deadline applies when tau converts the parsed line to a
Tau tree and infers its types. When a command reads a value of type
`tau` during a run or an API call parses text, the parser stops reading
at the command's limit and the command reports that limit. The parser
itself finishes its error report for a text it stopped reading and its
parse tree for a text it read in full. A spec file read by a run (its
setup), `tau gen` or `tau compile` counts the same: its reading is part of
the time of the command that reads it, and tau stops reading it once the
reading alone has taken the time limit, and answers `time limit reached`
(on Windows and in WebAssembly, the limit is checked between chunks of the
file). The memory the reading takes is not counted: the memory of a
command is what it adds once it is read.

```bash
tau --time-limit 60 --memory-limit 4096 -e "realizable G (F (o1[t] = i1[t]))."
TAU_TIME_LIMIT=60 tau spec.tau
```

and in the REPL `set time-limit 60`, `set memory-limit 4096`.

A program that uses tau as a library can give each call limits of its own, and
can cancel a call from another thread. In C++, `with_limits(l, [&] { return
api<node>::sat(spec); })` makes one call under the `call_limits` `l`: a time in
milliseconds and a memory in MB, each in place of the option, 0 for none, and a
`cancel_token`. In Python every call that works takes `limits=`:

```python
stop = tau.CancelToken()
r = tau.realizable(spec, limits=tau.Limits(time=2.5, memory=512, cancel=stop))
# meanwhile, on another thread:
stop.cancel()
```

A cancelled call ends as one stopped by a limit does, with the error `the call was
cancelled` and no value, and the next call works as before. The token is seen
wherever a limit is checked, a wait for a Spot tool among them, usually within
a tenth of a second. A question that the bitvector solver has worked on for a
tenth of a second goes on in a child process, which the cancellation ends; one
that solves for the values of a step is asked again in turns of doubling length,
so there a cancellation can wait as long as the question has taken so far, and so
it can on Windows, which has no such child. No answer depends on whether a call can
be cancelled.

A step of a run is taken whole or not at all. When it ends with an error, be it a
limit, a cancellation, an input it refuses, an output that cannot be written or an
update whose file cannot be opened, the run is as it was before the step: its time,
its specification with the revisions, and every value it remembers. It can be given
the same step again, for instance with a longer time, or another one. The same holds
for `update`. What the step wrote to a file or a stream before it failed stays
written, and is written again when the step is taken again; an input stream gives the
step the value it gave it before. `tau` itself ends a run at a step that fails.

`ltl-timeout` (and `-T`), `ltl-closed-regions-timeout`,
`ltl-data-game-max-nodes`, `ltl-data-game-max-memo`,
`ltl-data-game-max-combinations` and `ltl-qe-max-vars` are not options:
tau answers each name with `Unknown option`. The two limits bound `ltlsynt`
and the data game as any other part of a command, the bounds of the route
above are fixed, and the memo of the data game is emptied when full.
`bv-solve-timeout` is an option, the bound of its own part of a command.
`compile-build-timeout` is also an option, but it has no effect: the cmake
build of `tau compile` is bounded only by the limits of the command.

### Options and the environment

Every limit, flag and algebra option of tau is an option of the options
repository. An option has one name on every surface:

- the command line: `--time-limit 60`
- the REPL: `set time-limit 60`, `get time-limit`
- the environment: `TAU_TIME_LIMIT=60`
- the C++ API: `api<node>::set_option("time-limit", "60")`,
  `api<node>::get_option("time-limit")`
- the bindings: `set_option("time-limit", "60")` in Python and
  JavaScript

The variable of an option is `TAU_` plus the name in upper case, with `-` as
`_`. tau reads the environment once at start. A flag on the command line and a
later `set` write over the value of the variable. The options of the
executable alone have no variable (`severity`, `benchmarks`, `charvar`,
`print-types`, `status`, `error-quits`, `indenting`, `highlighting` and the options of the
command line such as `evaluate`): of them only `color`, `cxx` and `sdk-dir`
read one, and `TAU_CHARVAR=false` changes nothing. A bad value in a variable is
an error, and tau exits with 1. A count above the largest value it holds is an
error too, never a wrapped value; only `time-limit` and `memory-limit` take their
largest value instead. Zero is a value, not an absence. For every
cap here it means unlimited, and for a timeout it means no limit, unless the
text or the table says otherwise. The following variables belong to no option, all
hooks of the tests: `TAU_TEST_DATA_GAME_MAX_NODES` caps the node table of
the data game (0, the default, leaves the table its own caps), and a value
that is no count is an error too; `TAU_TEST_DATA_GAME_NO_FORMULAS=1` plays
the data game on codes alone. Its value must be `0` or `1`.
`TAU_TEST_DATA_GAME_TURNS=NODES,WORK,GROWTH` sets the first turns in which the
data game tries codes and formulas and how the turns grow, and `0` plays none:
it changes the time of an answer, never the answer.

An algebra declares its own options, named `<ba>-<option>`. They exist when
that algebra is in the pack. `qlt` declares the retired `qlt-t3-cap`
(default 20, at most 30, and 0 means 30), `qlt-const-output-max`,
`qlt-cells-budget` and `qlt-cells-max-params`, which stay settable but have no
effect (the semantic revision `qlt-t3-cap` capped is removed, no
constant-output fast path enumerates assignments, and a decision by cells has
no count cap, see below). `hsb`
declares the retired `hsb-max-dimension` and `hsb-max-dnf-clauses`, which
stay settable and have no effect. `nlang`
declares `nlang-http-timeout`
(seconds per LLM request, default 0 = no cap), `nlang-cache-max` (entries of
each answer cache of the oracle, a full cache is emptied, default 65536, 0 =
no cap) and `nlang-max-tokens` (tokens per
reply of an Anthropic model, default 16000, and 0 means the default). The options of `bv` are listed
under [REPL options](#repl-options). The tau algebra
uses the prefix `ba-`: `ba-component-factoring` and `ba-decision-pins`.
`qlt-t3-cap` reads `TAU_QLT_T3_CAP`, and `bv-blastdepth` reads
`TAU_BV_BLASTDEPTH`, by the same rule.

The limits of the engine:

| Option | Default |
|--------|---------|
| `spec-size-warn` | 0 (off) |
| `revision-history-steps` | 32 (0 = every step) |
| `revision-by-rule` | off |
| `block-max-splits` | 0 (no effect) |
| `block-max-rounds` | 0 (no effect) |
| `ba-decision-pins` | 4096 (0 = none) |
| `cqe-max-clauses` | 0 (no effect) |
| `lgrs-max-vars` | 8 |
| `block-squeeze-cap` | 64 (no effect) |
| `max-def-passes` | 0 (no effect) |
| `max-enum-steps` | 0 (no effect) |
| `max-probe-steps` | 0 (no effect) |
| `max-rewrite-rounds` | 0 (no effect) |
| `normalize-timeout` | 0 (no limit) |
| `cache-bound` | 4096 (0 = unbounded) |
| `bf-dependence-max-nodes` | 65536 |
| `log-max-nodes` | 10000 |
| `gc-min-size` | 256 |
| `gc-growth-factor` | 1.5 (<= 0 disables the growth-triggered sweeps) |

A program that `tau compile` builds reads the same variables at start, and
its command line takes every core and algebra option by its long name beside
its own (see `--help` of the program).

An algebra also declares options that are a flag or a text, on the same
surfaces. The text options are those of the `nlang` oracle:
`--nlang-provider`, `--nlang-endpoint`, `--nlang-model`, `--nlang-api-key`
and `--nlang-effort`, beside the flag `--nlang-fallback`. In the REPL
`set nlang-model claude-opus-5-5` or
`set nlang-endpoint = http://localhost:8080/v1` writes one and
`get nlang-model` reads it; a text takes letters, digits and `. - _ : /`.
A `.` with no space around it is part of the text, as in
`set nlang-model gemini-2.0-flash`; one with a space after it ends the command.
A text with any other character, such as a space, goes in double quotes, which
take the escapes of a [file name](#streams), so `\"` writes a `"` and `\\` a `\`.
Empty quotes clear the option: `set nlang-model ""` goes back to the default.
The table of the [`nlang` section](#nlang--natural-language-boolean-algebra-experimental)
lists each with its environment variable and its default.

**Other environment variables.** `TAU_BA_COMPONENT_FACTORING` sets the
option `ba-component-factoring` at start, and `--ba-component-factoring` /
`set ba-component-factoring` write it later (the decision by components
is taken on a formula of `always` clauses that read their streams at the
current step and at steps back, and declined where a unit refers to
absolute time, through a `sometimes` clause, a stream read at a fixed time
point or a constraint on the time point, and where an `always` clause holds
a temporal operator of its own, so that the whole formula decides).
`TAU_BV_CASE_SPLIT` and `TAU_BV_QUANTIFIER_FREE_DECISION` set `bv-case-split`
and `bv-quantifier-free-decision` at start, and the flag or `set` writes them
later. The nlang oracle takes
`TAU_NLANG_PROVIDER`, `TAU_NLANG_API_KEY`, `TAU_NLANG_ENDPOINT`,
`TAU_NLANG_MODEL`, `TAU_NLANG_EFFORT`, `TAU_NLANG_MAX_TOKENS`,
`TAU_NLANG_HTTP_TIMEOUT`, `TAU_NLANG_CACHE_MAX` and
`TAU_NLANG_FALLBACK` into its `nlang-*` options at start, and, when no key is
given, the provider's own `OPENAI_API_KEY` / `ANTHROPIC_API_KEY`, which it
sends to that provider's own host only. `nlang-endpoint` takes an `https`
address, or `http` to this machine.
One diagnostic flag changes logging
only, never a verdict: `lean-decide-crosscheck`
(`TAU_LEAN_DECIDE_CROSSCHECK=1`) re-decides the lean constant tests through
the full path and reports disagreements. `phi-delta-crosscheck`
(`TAU_PHI_DELTA_CROSSCHECK`) is retired and has no effect: the closed-form
Φ_Δ of the atomless algebra it compared against the solver is removed.
`spot-bin`
(`TAU_SPOT_BIN`) names a directory searched for `ltlsynt`, `autfilt`,
`ltlfilt` and `ltl2tgba` before the Spot folder of an installed package and the `PATH`.
`TAU_CODEGEN_RUN_SDK_LINK_TEST`
opts the codegen test suite into a minutes-long real `cmake` build.

**Execution**: a `run` of a realizable LTL formula that the data game does not decide
plays the game on the machine that `ltlsynt` found. `ltl` shows that machine as one
`G(φ)` formula: a strategy of one state (common for F, G(F), R, W) by the guard of its
loop, one of more states with outputs of its own (`o__ltl_ms0__`, `o__ltl_ms1__`, …)
that hold the state in binary, ⌈log₂ k⌉ of them for k states. The self-check of a
realizable verdict says that it did not run for a set of programs that reads `this`.

### Operator precedence

Tau reads temporal formulas as Spot does. The prefix operators bind
tightest, the binary temporal operators come next, and the propositional
connectives bind loosest:

```
!, F, G, O, H  >  U, R, W, S, T  >  &&  >  ^^  >  ||  >  <->  >  <-  >  ->  >  ex  >  all  >  ?:
```

The [semantic operators](#semantic-operators) stand above all of these and bind
loosest, `-` before `&&&` before `|||`: `-a && b` is `-(a && b)`. In `-x = 0` the `-` is
none of them but that of the term `x` (see
[A `-` before a term or a specification](#a---before-a-term-or-a-specification)).

So `G a && b` is `(G a) && b`, `G a -> b` is `(G a) -> b`, `!a U b` is
`(!a) U b`, `G a U b` is `(G a) U b`, and `a U b && c` is `(a U b) && c`.
`G(A) && F(B)` is the conjunction of `G(A)` and `F(B)`. Write `G(a && b)` to
apply `G` to a conjunction.

`U`, `R`, `W`, `S` and `T` share one level and group to the right:
`a U b U c` is `a U (b U c)`, and `a R b U c` is `a R (b U c)`. The printer
always parenthesises a binary temporal operand of a binary temporal operator.

### Multi-type LTL formulas

A formula can use several types. Each stream has one type. Use
different names for streams of different types, as in `o1:tau` and
`o2:sbf`. In a comparison the two values must have matching types.
A cast, an operator between algebras or arithmetic under `overflow off`
can give a term a different type from its operands.

For example, `realizable` answers each of these with `T`:

| Formula | Result |
|---------|--------|
| `(F (o1[t]:tau = 1)) && (F (o2[t]:sbf = 1))` | REALIZABLE |
| `(F (o2[t]:sbf = 1)) && (F (o3[t]:bv[8] = 1))` | REALIZABLE |
| `(G (o2[t]:sbf = 1)) && (F (o3[t]:bv[8] = 1))` | REALIZABLE |
| `(G (o1[t]:tau = 1)) && (F (o3[t]:bv[8] = 1))` | REALIZABLE |
| `(G (o1[t]:tau = 1)) && (G (o4[t]:tau = 0))` | REALIZABLE |
| `(G (o2[t]:sbf = 1)) && (G (o5[t]:sbf = 0))` | REALIZABLE |
| `(G (o1[t]:tau = 1)) && (G (o2[t]:sbf = 1))` | REALIZABLE |
| `(G (o1[t]:tau = 1)) && (G (o3[t]:bv[8] = 1))` | REALIZABLE |

When combining two `G` sub-formulas, of the same type or not, write either
`G(phi_A && phi_B)` or `G(phi_A) && G(phi_B)` — the two are semantically
equivalent and tau-lang automatically merges the latter form into a single
`G` before normalization.

### Reads that find no value

`o1[t-1]` at step 0 asks for a step that does not exist. An update can ask for
a step that the run has dropped, or for an input that nobody gave. What a
comparison means then depends on where it stands:

| Where the read stands | What is missing | Plain, `o1[t-1] = x` | With a star, `o1[t-1*] = x` |
|---|---|---|---|
| a specification, infinite traces | a step before step 0 | true or false, each comparison on its own; refused if the answer hangs on it | true |
| a specification or a value, finite traces | a step before step 0 or after the last | false | true |
| a value `{ ... }:tau` that is compared, infinite traces | a step before its step 0 | one unknown value; two values are equal when they hold the same programs for each of them | refused, unless a plain read goes as far back |
| an update | a step that never was: before the run, or before the output existed | one unknown value; refused if the set of programs hangs on it | true |
| an update | a step that the run has dropped (`revision-history-steps`) | one unknown value; refused if the set of programs hangs on it | the same as plain, for the step had a value |
| an update | an input that the run did not read | one unknown value; one program has to do for all of them, else refused | true |

"True" and "false" speak of `=`, `<` and `>`. `!=` is the negation of `=`, and
on a total order `<=` and `>=` negate `>` and `<`; there it is the other way
round. "One unknown value" is the same for every read of that step, so
`o9[t-1] = 1 || o9[t-1] != 1` asks for nothing in an update, while a
specification from step 0 that hangs on it is refused. A refusal names the
read. A guard such as `[t > 0] -> ...` keeps a read from being asked where
there is nothing.

**Past operators** (`O`, `H`, `S`, `T`, `once`, `historically`, `since`) begin
where the text begins that they stand in: in a specification at step 0, in a
value at its own step 0, in an update at the first step at which it holds. They
never look at the steps before. A rule that is running and that an update
leaves alone goes on with what its operators remember. What an update shall
know of an event long ago has to be recorded on a stream from the start, see
[Pointwise revision details](#pointwise-revision-details).

### Lookback initialization

Every statement of a specification starts at step 0: the formula that
`sat`, `unsat`, `valid`, `realizable`, `unrealizable`,
`unrealizable_core`, `explain`, `run` or `ltl` (which prints the verdict
of `realizable`) takes, and the main formula of a spec file, is asked from
step 0 on, each `always`, `sometimes` and `until` statement and each
fixed position alike. So is the formula such a command takes through a
history reference (`sat %1`) or a call written alone (`sat p()`). A
formula entered alone stands for the formula as typed. A result stored
by a command stands for the result, with the start of each delayed
statement written as a time constraint. Both can be used alone, inside
a formula or in a definition. When normalization introduces a relative read,
a history entry can retain the original quantified formula for a later decision.

On an infinite trace a plain read `x[t-k]` with `t < k` asks for a
*missing sample*. Each comparison that needs it has a truth value of
its own at that step. Every visit to that occurrence at that step
uses the same truth. Two occurrences with the same text can differ.
Tau refuses a specification if these choices can change its truth
on any trace. It names a read. The cases below describe where Tau
can make this check. Other cases can be refused as unsupported.

For a value in braces see [Program-level combination of specifications](#program-level-combination-of-specifications).
For a finite trace see [Finite traces](#finite-traces-ltlf).

1. **A read under a time constraint.** `always ([t > 0] -> o1[t] = o1[t-1])`
   reads `o1[t-1]` only from step 1 on, so no choice matters there. Such a
   statement starts at step 0 like any other, and so do the statements
   beside it. `(always ([t > 0] -> o1[t] = o1[t-1])) && (always o2[t] = 0)
   && o2[0] = 1` is unsatisfiable.
2. **`always` and `sometimes` over a formula without temporal operators.**
   At each step before the deepest lookback of the formula, the statement
   is read at that fixed step. A comparison that reads before step 0 there
   can drop out by the time constraints around it. For a comparison
   left open, see 7. A refusal names the read and the step. In
   `always o1[t] = o1[t-1]` the truth of the comparison at step 0 matters.
   Tau refuses it. Write `always ([t > 0] -> o1[t] = o1[t-1])` or
   `always o1[t+1] = o1[t]`. How far back a read goes is not
   limited. A formula whose last step written out, the lookback less 1 plus the
   furthest forward read, is past the last time point Tau represents is refused.
3. **`always sometimes` and `sometimes always`** over a formula without
   temporal operators accept lookbacks on infinite traces.
   `(always o1[t+1] = 1) && (always sometimes o2[t-2] = 0) && o1[2] = 0` is
   unsatisfiable.
4. **A fixed position**, such as `o3[0] = o1[0]`, holds at the step it names.
5. **A formula with `t` outside every temporal operator** is not read at
   all: such a command refuses it as too open ("Time t occurs outside a
   temporal operator"), before the start at step 0 reads it, with or
   without a read back. So `o1[t]:bv[8] = o1[t-1] + {1} && o1[0] = 0` and
   `([t > 0] -> o1[t]:bv[8] = o1[t-1] + {1}) && o1[0] = 0` are both refused; write
   `(always ([t > 0] -> o1[t]:bv[8] = o1[t-1] + {1})) && o1[0] = 0`. (A bare `1`
   over a bit vector is all ones, so `o1[t-1] + 1` would count down, see
   [`0` and `1` in bitvectors](#0-and-1-in-bitvectors).)
6. **Negation, implication and equivalence around statements.** Tau reads
   `!always B` as `sometimes !B`, `!sometimes B` as `always !B` and
   `a -> b` as `!a || b`. Expanding `<->`, `^^` or `? :` can copy a
   comparison. All copies of one written occurrence share its truth value
   at a given step, including at a missing sample (see 7).
   A `sometimes` statement under an `||`
   takes the fixed steps up to the deepest lookback of the whole formula.
   So `valid (always ([t > 0] -> o1[t] = o1[t-1])) <-> !(sometimes ([t > 0]
   && o1[t] != o1[t-1]))` is `T`.
7. **A missing sample in a run or a decision.** A comparison that still
   reads a missing sample at a fixed step after the folding of 2 keeps a
   truth value of its own there. Writing it twice gives two independent
   choices. The command checks whether any choice changes the truth
   of the specification on even one trace. If it does, the command refuses
   the specification and names the reads that matter. Otherwise all choices
   agree and the verdict stands. `ltl` and `run` check the same condition
   before showing a game or playing the first step.

   `realizable always i1[t-1]:sbf = 1` is refused. To start checking at
   step 1 write `realizable always ([t < 1] || i1[t-1]:sbf = 1)`. This gives `F`.

   `(G o1[t]:bv[1] = 1) && (G (o1[t-1]:bv[1] = 1 -> o1[t]:bv[1] = 1))`
   plays 1 from step 0.
   `realizable always (([t >= 1] || i1[t] = 0) && (sometimes o1[t-1] = 1))`
   is `F`. `valid (always (o2[t] = 1 && o1[t-2] = o1[t-2])) -> (always o2[t] = 1)`
   is `T`. Both `sat !(always o1[t] = o1[t-1])` and
   `valid (always o1[t-1] = 0) -> o2[0] = 1` are refused.
   `sat always (o1[t]:sbf = 0 <-> o1[t-1]:sbf = 0)` is refused, too, and with
   `&& (always o2[t]:sbf = 0) && o2[0]:sbf = 1` beside it the answer is `F`.

   A verdict on a history reference uses the same check. A core or an
   `after` query requires the remaining reads to be settled.
8. **Any other temporal statement beside a read back**: an `until`,
   `release` or `weak_until`, a past operator, and temporal operators over
   each other, also under a negation. The steps before the deepest lookback
   of the formula are written out as in 2, and each operator goes on from
   there. So a request that is answered at some later step may stand beside
   a stream that remembers the step before: `realizable (always (i1[t] = 1
   -> (sometimes o1[t] = 1))) && (always ([t > 0] -> o2[t] = o1[t-1]))` is
   `T`. A comparison that reads before step 0 must drop out as in 2, and is
   read as in 7 by the commands named there: `realizable
   (o1[t-1] = 1) until (o2[t] = 1)` is refused, and
   `realizable ([t > 0] && o1[t-1] = 1) until (o2[t] = 1)` is `T`.
   For `G F B` and `F G B`, rule 3 applies when B has no temporal operator.
9. **Calls start as their bodies do.** Tau writes out a call before checking
   an argument that reads back. After `a(x:sbf, y:sbf) := y = 0`,
   `sat G a(i1[t-1]:sbf, 0:sbf)` gives `T`. With
   `rules() := always ([t > 0] -> o1[t] = o1[t-1])`,
   `valid rules() -> (always o1[t] = o1[0])` gives `T`.
   `p(x) := o1[t-1] = x. sat (G ([t > 0] -> p(0))) && o1[0] = 1` is `F`.
   The same rule applies at a given recurrence index. Without an index,
   Tau calculates the fixed point first and checks the resulting formula.
   For missing reads in the rounds see
   [Known recurrence relation limitations](#known-recurrence-relation-limitations).
   The surrounding formula can supply the type of a stream in the body.
10. **Refused as not supported yet** beside a read back: a quantifier with a
   temporal operator in its scope whose value no step names.

Each eligible clause is delayed by its own furthest forward read. Clauses
that must move together use their largest delay. The time constraints
preserve the start at step 0. For example,
`(always o1[t] = 0) && o1[0] = 1 && (always ((o2[t+1] = 1) since (o3[t] = 1)))`
is unsatisfiable.

The statements of a `{ }` constant start at step 0 too, so `{ A && B }:tau` and
`{ A }:tau & { B }:tau` are one set of programs: with
`always ([t > 0] -> o1[t] = o1[t-1])` as `A` and `always o3[t] = 1` as `B`
both ask `o3[0] = 1`. In a constant on infinite traces, the read
`o1[t-1]` at step 0 has the value of `o1[-1]`. It belongs to the past.
Here are four comparisons on infinite traces.

```
valid { always o1[t] = o1[t-1] }:tau <= { o1[0] = o1[-1] }:tau                       T
valid { always o1[t] = o1[t-1] }:tau & { o1[-1] = 1 }:tau <= { o1[0] = 1 }:tau       T
valid { always o1[t] = o1[t-1] }:tau = { always ([t > 0] -> o1[t] = o1[t-1]) }:tau   F
valid { always o1[t] = 1 }:tau <= { always o1[t] = o1[t-1] }:tau                     F
```

Tau can compare unions of statements side by side within a work
limit. Otherwise it uses the general procedure, which can take longer
or end without a verdict, and is never answered wrongly for that reason.
A constant that reads back beside a quantifier around a temporal
operator is refused, unless its normal form is without that quantifier,
as it is for a type of finitely many values, or one value of its
variable serves every step. A formula that
calls a definition with a read back is refused where 10 above says so, and the first steps of an
update are described in [Pointwise revision](#pointwise-revision).
`run` follows infinite traces only: under
`ltl-semantics finite` it refuses the specification (see
[Finite traces (LTLf)](#finite-traces-ltlf)); a `run` with `ltl-semantics infinite` in force
reads its formula as a decision over infinite traces does, also a
history entry stored under finite semantics. A formula that reads back beside a capture is
refused. For the past of a value see
[Program-level combination of specifications](#program-level-combination-of-specifications).
For example, `{ always o2[t] = 1 && i1[-1] = 1 }:tau = 0` is `F`.
There is a program where the past input was 1.

A warning names a time constraint that holds at no step, such as `[t < 0]`, since
it then has no effect.

### Known LTL limitations

- **Data quantifiers under temporal operators**: an `ex` or `all` over streams
  under a temporal operator that the normalizer does not eliminate is one
  proposition of the skeleton when its streams and variables are all
  bitvectors and no temporal operator is in its scope (see
  [Realizability algorithm](#realizability-algorithm)):
  `realizable F(all x:bv[8] (o1[t]:bv[8] * x = i1[t]:bv[8] * x))` is `T`.
  A quantifier with a temporal operator in its scope is
  moved under that operator, replaced by the value the formula names (under any
  connective, and in each of its cases), decided
  for both truth values of a part that does not read its variable (as in
  `G(ex x:sbf (o1[t]:sbf = x <-> F(o3[t]:sbf = 0)))`), or
  expanded over the values of a `bv[n]`
  variable (see [Semantics](#semantics)), and is then decided. Over any other
  type (`qlt`, `sbf`, `tau`, ...), with a temporal operator in its scope
  where none of this applies
  (`(G(all x:sbf F(o1[t]:sbf = x))) && (G([t > 0] -> o1[t]:sbf != o1[t-1]:sbf))`), it has no
  proposition, and where none of the rules below settles the formula either no verdict
  is given: the command says that no rule decides this quantifier around a temporal
  operator. The formula has a meaning, and
  such a quantifier keeps it (under an `always` it may pick a fresh value at each step).
  In general, satisfiability with such quantifiers over infinite words is
  undecidable. See Demri and Lazić, [LTL with the Freeze Quantifier and
  Register Automata](https://arxiv.org/abs/cs/0610027).
  With `ltl-fixpoint-route off` a quantifier that has no temporal operator in its scope
  has no proposition either where it reads an uninterpreted constant or, over finite
  traces, an earlier step. The message names the option: with the direct route on such a
  formula is answered.
  These rules settle a formula with such a quantifier:
  - The answer does not depend on the quantifier.
    `sat always (o2[t]:sbf = 0 || (all x:sbf sometimes o1[t]:sbf = x))`
    is `T` and `run` can play it.
    `sat (always (all x:sbf sometimes o1[t]:sbf = x)) && (always o1[t+1]:sbf = 0) && o1[3]:sbf = 1`
    is `F`.
  - A single choice works wherever any choice works, for all steps and
    stream values. `realizable ex n:sbf always (o1[t]:sbf | n) = 1` is `T`.
  - The value is the first move of a player. Where a program can name a value for `ex` at
    step 0 and keep to it, the answer is `T`, and `run` plays that program:
    `realizable ex x:sbf always (o1[t]:sbf = x | i1[t]:sbf)`. Where the inputs can name a
    value for `all` at step 0 that no program can meet, it is `F`:
    `realizable G(all x:sbf F(i1[t]:sbf = x))`, and
    `realizable (all x:sbf sometimes o1[t]:sbf = x) && (always o1[t]:sbf = 0)`. Without
    inputs an `ex` outside every temporal operator goes away so: the answer is the one of
    its scope with an output of step 0 for the variable.
  - One value for all steps, of a body that reads step `t` alone, over infinite traces:
    `realizable ex x:sbf always i1[t]:sbf != x` is `F`.
    The answer is `T` exactly when some value of `x` has, for
    all inputs of a step, outputs that meet the body. This rule gives a verdict and no
    strategy: with `ltl-witness`, `ltl-export-strategy` or `explain`, and with
    `ltl-fixpoint-route off`, a formula that no other rule settles is refused.
  - On infinite traces the direct route can decide goals that can be met
    arbitrarily late. This rule gives a verdict from step 0 without a request
    for a strategy. It requires a closed formula with no inputs, uninterpreted
    constants, values of type `tau`, past operators or starred reads. A formula
    that reads fixed steps alone, from step 0 on, can have inputs too:
    `realizable o1[1]:bv[8] = i1[1]:bv[8]` is `T`, and
    `realizable o1[0]:bv[8] = i1[1]:bv[8]` is `F`, since `i1[1]` comes later.
    Each invariant must constrain only one step at a time. A goal can read
    several relative steps, with no fixed read or deadline. These conditions
    apply after normalization. Quantifiers can surround `sometimes` or
    `always sometimes`, or stand between the two operators.
    `realizable all x:sbf sometimes o1[t]:sbf = x` is `T`, and so is
    `realizable all x:sbf always sometimes o1[t]:sbf = x`. The elements
    of `sbf` are countable. Putting the quantifier between the operators
    also works. `realizable G(all x:sbf F(o1[t]:sbf = x))` is `T`.
    The same rule applies to `qlt`, `qint` and `str`. It can apply to
    one [independent part](#compositional-synthesis) even when another
    reads an input. It does not cover `sometimes always`.
    For the quantified examples `run` reports "not executable: it is realizable",
    since the rule gives no program.
  - Time constraints end every temporal operator in its scope, over infinite traces. The
    steps that they leave are written out. So no program meets
    `all z:sbf sometimes ([t < 2] && o1[t]:sbf = z)`, as two steps show no more than two
    values.

  Where such a rule gives an answer and no program, `run` says that answer, and refuses.

  A quantifier outside every temporal operator is asked at step 0, as every statement is.
  `run` refuses such a specification when it has the update stream `u` or reads
  `this`, also where `realizable` is `T`: an update revises what was written, and
  the program that is played says less. For the same reason the API refuses to
  update a run of such a specification.
- **Past over future in `run`**: `run`, compiled programs and the AIGER
  export play the formula with the identities of
  [Full LTL operators](#full-ltl-operators) applied. Those that hold at
  every step, such as `O (G χ)` = `G χ`, apply wherever a clause starts, so
  `(o1[t] = 1) W (O (G (i1[t] = 1)))` runs. Those that hold at step 0
  alone, at the root and under a root `always`, apply only when the always
  part starts at step 0. Every statement of a formula played from step 0
  starts at step 0 (see
  [Lookback initialization](#lookback-initialization)). With a lookback in
  the formula the steps before it are written out and the rest is read from
  the lookback on, where these identities do not apply. For a past operator
  over a future operand that remains,
  `run` plays the game `realizable` decides with (see
  [Full LTL operators](#full-ltl-operators)). On the direct fixpoint route
  its flags remember what the past operator still asks, and nothing has to be
  predicted. Where the route leaves the formula, `run` first plays the tester as
  an output, which has to predict the inputs. Where the formula reads the
  operator in one polarity only, the output need only lie on one side of the
  operator's value: at or below it where the formula reads it as it is, at
  or above it where the formula reads it negated. `run` plays
  `(o1[t] = 1) W (O (F (i1[t] = 1)))` and, as an update,
  `G((o2[t] = 1) || !O((i2[t-1] = 1) && G(i3[t] = 0)))`.
  Neither `ltl-witness` nor `explain` shows that game's counter-strategy.
  Where it loses, `run` plays the game of the hidden tester: the tester is
  the environment's, fixed by its definition, and the system does not see
  it, so the strategy reads only the streams. This is the game that decides
  where the formula reads the operator both ways, under `<->`, `^^` or a
  condition, or where a future operator outside it settles what that side
  leaves open, as in `G(!O([t > 0] && i2[t-1] = 1 && G(i3[t] = 0)) ||
  G(i3[t] = 0))`, which holds on every run. A loss of the
  hidden-tester game is exact: `realizable` answers F, and `run` has no
  strategy to play.
- **Fixed steps beside relative time**: a fixed step (`i1[0]`, `o1[0]`) reads
  one value of the run, and it mixes with relative time (`o1[t]`) under any
  temporal operator: `F(o1[0] = 1 && o1[t] = 0)` and
  `F(G(o1[0] = 1) && o1[t] = 0)` are realizable, and so is
  `(G(i1[0] = 0 && o1[t] = 0)) || (G(i1[0] != 0 && o1[t] = 1))`, where the
  program reads `i1[0]` at step 0 and keeps to one clause. A fixed step
  later than the step that reads it is read when the run reaches it:
  `G([t >= 3] -> (o3[t] = 1 <-> i1[3] = 1)) && F(o2[t] = 1)` is realizable,
  while `G(o3[t] = 1 <-> i1[3] = 1) && F(o2[t] = 1)` is not, since the
  program would have to know `i1[3]` at step 0. A comparison that reads a
  fixed step and step `t` together, such as `F(o2[t] = 1 && o3[t] = i1[0])`,
  reads a hidden copy that takes the value of the fixed step at its step and
  keeps it, and before that step the value ahead. So does a quantifier that reads
  both, as in `G(ex x:bv[4] (o1[t]:bv[4] * x = {3} && i1[0]:bv[4] * x = {1}))`. Over
  infinite traces it
  does so in a formula with `S` or `T` too, where the value ahead delays
  its clause (see the forward references under
  [Full LTL operators](#full-ltl-operators)). Over finite traces no clause
  is delayed: the comparison alone reads the value ahead, false where the
  trace ends before the fixed step, inside `S` or `T` too, whose tester
  then reads the future, as one over a future operand does. There a later
  fixed step of a bitvector of at most `ltl-fixed-step-split-max-bits`
  bits (2 by default) is split into its values instead, one case per
  value; a wider one, or one of any other type, reads its held copy. The
  split repeats its latches and the testers of `S` and `T` for each value.
  Infinite traces always use the held copy.
- **No `X` operator**: `X` is not a keyword. In `G(X o1[t] = 1)` it is read
  as a variable `X` conjoined with `o1[t]`, and a warning says so (the same
  for `Y`); a specification command then refuses the free variable `X`. A next-step
  condition is a forward index, `o1[t+1]` (see [Grammar](#grammar)).
- **Finite traces decide only**: `ltl-semantics finite` reads a specification
  over the finite traces of LTLf for `sat`, `unsat`, `valid`, `realizable` and
  `unrealizable`; `run`, `gen`, `gen --aiger` refuse it, and a
  realizable verdict is not checked by the `ltl-self-check-steps` run.
- **Nesting depth**: the parser shapes a parse tree with a stack frame per
  level, so an input whose parse tree, before the parser shapes it, has more
  levels than the stack of the thread that reads it holds is refused with a
  parse error that says it is nested too deeply and names the limit, before
  it overflows the stack. The limit uses half the thread's remaining stack at
  about 400 bytes a level, and never fewer than 10000 levels.  The `tau`
  executable, and a program `tau compile` builds, reads on a thread with a
  stack of 1 GiB (an eighth of an address-space limit at most; the main
  thread when its own stack limit is as large or unlimited), where the limit
  is about 1.3 million levels, so
  formulas tens of thousands of levels deep are read; on a stack of 8 MiB,
  as a program that uses Tau as a library may read on, it is about 10000.
  The executables of an MSVC build link a 16 MiB stack, and the wasm builds
  keep 10000.  This holds for a REPL line, a spec file, a BA constant, an
  nlang constant and a TLSF file of `tau import-tlsf`.  A level of nesting
  is several levels of the tree: four for `!(...)` in a formula, four for
  `(...) + x` in a term, two for `not (...)` in an nlang constant.  The
  parser reads a repetition (`x*`) as a chain one level deeper per item, so
  a long run counts too: a comment, a string or a `DESCRIPTION`, or a long
  chain of one operator, deepens the tree a level per character or item and
  counts toward the limit the same way.  Below the limit, a formula nested
  deep enough may still exceed stack or memory limits in the steps after
  parsing; use shallower formulas or a larger stack when needed.

## **Program-level combination of specifications**

A program *realizes* a specification `S` when every run of it satisfies `S`,
whatever the inputs are: the environment chooses the inputs, and the program
chooses each output from the inputs up to its step. A constant of type tau,
`{ S }:tau`, stands for the set of programs that realize `S`, and type tau
is one Boolean algebra of these sets. Its operations are the operations on
sets of programs:

| term | set of programs |
|---|---|
| `{ S }:tau` | the programs that realize `S` |
| `x'` | the programs outside `x` |
| `x & y` | the programs in both |
| `x \| y` | the programs in one of them |
| `x ^ y` | the programs in exactly one of them |
| `0`, `{ F }:tau` | no program |
| `1`, `{ T }:tau` | every program |
| `x = 0` | no program is in `x`: its specification is unrealizable |
| `x = 1` | every program is in `x`: its specification is valid |
| `x = y` | the same programs are in both |
| `x <= y` | every program in `x` is in `y` |

A value can read steps before step 0. On finite traces only a fixed
negative index names such a step. See [Finite traces](#finite-traces-ltlf).
The value gives one set for each choice of the values, inputs too, of the
samples that it reads there by name. Both operands of a comparison use the
same choice. `x = y` and `x <= y` must hold for every choice. `x != y`
means that the sets differ for **some** choice. In particular, `x != 0`
asks for one choice and one program in the set there. For example, `realizable { always o1[t] = i1[t] }:tau != 0`
gives `T`. A program can copy each input as it arrives. See
[Lookback initialization](#lookback-initialization) and, for values
passed to `u`, [Comparing updates](#comparing-updates).

Between specifications the same operations are written `-`, `&&&` and `|||`
(see [Semantic operators](#semantic-operators)): `{ S1 }:tau | { S2 }:tau`
is `{ S1 ||| S2 }:tau`, `{ S1 }:tau & { S2 }:tau` is `{ S1 &&& S2 }:tau`, and
`{ S }:tau'` is `{ -S }:tau`.

Inside the braces `!`, `&&`, `||` and the temporal operators act on
one trace at a time. The operations of type tau act on whole programs.

* In `{ S1 }:tau | { S2 }:tau` a program realizes one of the two
  specifications on every input sequence. It must keep the same side.
* In `{ S1 || S2 }:tau` the side can depend on the input sequence.

For example, `{ always i1[t]:bv[1] = 0 }:tau` and
`{ sometimes i1[t]:bv[1] != 0 }:tau` are both 0. The environment
controls `i1`. Their union
`{ always i1[t]:bv[1] = 0 }:tau | { sometimes i1[t]:bv[1] != 0 }:tau` is 0.
The disjunction
`{ (always i1[t]:bv[1] = 0) || (sometimes i1[t]:bv[1] != 0) }:tau` is 1.

The complement `{ S }:tau'` contains the programs that break `S` on
**some** input sequence. The negation `{ !S }:tau` contains those
that break it on **every** input sequence. For example,
`{ always i1[t]:bv[1] = 0 }:tau'` is 1 and
`{ sometimes i1[t]:bv[1] != 0 }:tau` is 0.
`{ always o1[t]:sbf = i1[t]:sbf }:tau'` holds every program that does not
copy `i1` to `o1`, and among them the program that always outputs 0. That
program is not in `{ sometimes o1[t]:sbf != i1[t]:sbf }:tau`, because on
the input that stays 0 it never mismatches.

For `&` the two readings agree. `{ S1 }:tau & { S2 }:tau` is
`{ S1 && S2 }:tau`. For example,
`{ always o1[t]:sbf = 0 }:tau &
{ always o1[t]:sbf = 1 }:tau = 0` is `T`.

Normalization, `solve` and quantifier elimination use the laws of Boolean
algebra on `'`, `&` and `|` between values.

`{ always o1[t]:sbf = i1[t]:sbf }:tau = { always o1[t]:sbf = 0 }:tau` is
`F`. The copier realizes only the first specification.
`{ always (i1[t]:sbf = 0 || o1[t]:sbf = 1) }:tau = 1` is `F`, as is
`valid always (i1[t]:sbf = 0 || o1[t]:sbf = 1)`. The program that
always outputs 0 breaks the rule when the input is 1.
`{ sometimes i1[t]:bv[1] = 1 }:tau` is 0.

### Values of type tau

A command that asks for a formula refuses a value on its own,
including a union, intersection or complement, even when a definition
names it. A comparison is a formula.

* For `realizable` and `sat` write `x != 0` to ask whether some program
  belongs to `x`. For `unsat` and `unrealizable` write the same comparison.
  The command itself reverses the answer. For instance, `unsat { A }:tau != 0`
  asks whether no program realizes `A`.
* For `valid` write `x = 1` to ask whether every program belongs to `x`.
  To inspect nonemptiness with `ltl`, `explain` or `unrealizable_core`,
  give the comparison `x != 0`.
* For `run` and `tau gen` give the specification without the braces.
  The operators `|||`, `&&&` and `-` combine specifications directly.
  For example, `run A &&& -B` asks for a program that realizes `A` and
  does not realize `B`.

`realizable { A }:tau & { B }:tau' != 0`, `sat { A }:tau & { B }:tau' != 0`
and `realizable A &&& -B` ask the same question.
`sat { always o1[t]:sbf = i1[t]:sbf }:tau & { always o1[t]:sbf = 0 }:tau' != 0`
is `T`.

**`u` and `this` in a decision.** `sat`, `realizable` and the test whether a `:tau`
constant is 0 (`{ ... }:tau = 0`) read `u` as an output stream and `this` as an input
stream of type `tau`. They ask whether outputs, `u` among them, can be chosen for every
input, `this` among them. For a comparison of a value of `u` see
[Comparing updates](#comparing-updates). These decisions do not follow the revisions `run` makes
with what `u` carries, and they do not put into `this` the specification that runs (see
[Pointwise revision](#pointwise-revision)). So `{always (this[t]:tau = 0)}:tau = 0` is
T, since no output makes every input 0, and `{always (u[t]:tau = 0)}:tau = 0` is F,
since 0 can be written to `u`. No complete procedure is known for a decision that does
follow the revisions: a specification that revises itself through `u` can carry out an
unbounded computation.

Braces around a term of type tau, `{{ S }}` or `{ { S }:tau }`, made a set
of programs in earlier versions. They are now a syntax error, with a hint to
write `{ S }:tau`, because the value `{ S }:tau` is itself that set. A
constant may still hold a comparison of constants inside its formula, as in
`{ { ex x ex y ex z (x & y | z) = 0 }:tau = 0 }:tau` (see
[Constants](#constants)).

A constant applies the definitions it holds first, then those of the
specification it is written in (also from the body of another definition
there, and in a constant inside a constant), then those of the session. They are read
as one text, rule by rule: a definition further out counts beside the nearer ones unless
one of them has the same head, or is a recurrence that takes its calls. So
`sat f[n]() := T. { f[0]() := F. always f[0]() }:tau != 0` is `F`, and `T` with `f[1]()` in
the place of the call. In
`g(x:sbf) := x = 0. { always g(o1[t]:sbf) }:tau != 0.` the constant is
`{ always o1[t]:sbf = 0 }:tau`. The calls in a definition go the same way: after
`foo(x:sbf) := x = 1` and `bar(x:sbf) := foo(x)` in the session,
`sat foo(x:sbf) := x = 0. { always bar(0:sbf) }:tau != 0` is `T`, since `bar` calls the nearest
`foo`, the one of the command. A redefinition changes the value from then on.

For nonemptiness on infinite traces, the program may choose the past
once for the whole expression. Both `i1[-1]` and `i1[t-1]` at step 0
read the same input there. So
`{ always (o2[t]:sbf = 1 && i1[-1]:sbf = 1) }:tau` is not 0.
`sat { always (o1[t] = o1[t-1] && o3[t] = o1[t-1]) }:tau != 0` asks whether
such a program exists. The answer is `T`. To run a copy starting at step 1,
enter `run 2 steps always ([t > 0] -> (o1[t]:sbf = o1[t-1] && o3[t] = o1[t-1]))`.
A plain specification starts at step 0 (see
[Lookback initialization](#lookback-initialization)). With semantic operators it
refuses a fixed step before step 0 (`i1[-1]`), and an operand that reads back
(`o1[t-1]` with no time constraint) reads what the same operand reads in braces, a value of the past.

The programs range over a fixed universe: each of the infinitely many input
streams is read by every program, and each of the infinitely many output
streams is written by every program, whether or not a specification names
it. A program may read an input that the specification does not mention, so
the answer never depends on which inputs are declared. A specification
names finitely many streams, and that is why free streams always exist (see
[Atomlessness and split streams](#atomlessness-and-split-streams)). So
`realizable -(o1[0]:sbf = 1) &&& -(o1[0]:sbf != 1)` is `T`, with no input
declared: one program outputs 1 first exactly when some input it reads, one
the specification does not name, is 1.

Inside a run the operations on tau-typed stream values are these
operations as well. `o1[t]:tau < o1[t-1]:tau` asks at each step for a
smaller set of programs (see
[Atomlessness and split streams](#atomlessness-and-split-streams)).

### Semantic operators

The operations of type tau, written between specifications, are the
semantic operators. `-S` is the complement of the programs of `S`,
`S1 &&& S2` the programs in both, and `S1 ||| S2` the programs in one of
them. So `-S` is `{ S }:tau'`, `S1 &&& S2` is `{ S1 }:tau & { S2 }:tau`,
and `S1 ||| S2` is `{ S1 }:tau | { S2 }:tau`. A specification written with
them is decided as its constant is: `realizable S` asks
`{ S }:tau != 0`, and `valid S` asks `{ S }:tau = 1`. The syntactic `!`,
`&&` and `||` act on each trace, and the semantic ones on whole programs:

```
# no program outputs 1 at step 0 on exactly the inputs that are 1, while
# outputting the same value at step 0 whatever the input: F
realizable (o1[0]:sbf = 1 ||| o1[0] = 0) &&& (i1[0]:sbf = 1 <-> o1[0] = 1).
# the copier never outputs 1 on the input that stays 0: T
realizable G(o1[t]:sbf = i1[t]:sbf) &&& -(F(o1[t] = 1)).
```

They stand only at the top level of a specification, which includes the
specification inside the braces of a constant: `{ A ||| B }:tau` is
`{ A }:tau | { B }:tau`. A semantic operator under a syntactic one
(`(-A) || B`, `!(-A)`, `G(-A)`, `all x (-A)`) or in a definition is refused,
with an error that says they are allowed only at the top level. Every
syntactic operator binds more strongly than the semantic ones. Among the
semantic ones, `-` binds most strongly, then `&&&`, then `|||`, and the
binary ones group to the right. So `-a && b` is `-(a && b)`,
`a &&& b && c` is `a &&& (b && c)`, and `a ||| b &&& c` is
`a ||| (b &&& c)`.

Each operand is read as a constant of its own: a stream typed where it is
written in one operand is typed so in every operand of the expression (as
`o1[0]` above). `sat` and `realizable` ask whether some program is in the
set, `unsat` and `unrealizable` whether none is, and `valid` whether every
program is. Give `run`, `ltl` and `explain` the specification with its
semantic operators, without braces. Two expressions hold the same programs when the one
that holds the programs in exactly one of them is empty:

```
tau> realizable G(o1[t]:sbf = i1[t]:sbf) &&& -(G(o1[t]:sbf = 0))
%1: T
tau> realizable G(o1[t]:sbf = i1[t]:sbf) &&& -(G(i1[t]:sbf = 1 -> o1[t]:sbf = 1))
%2: F
tau> realizable (G(o1[t]:sbf = 1) ||| G(o1[t]:sbf = 0)) &&& G(i1[t]:sbf = 1 <-> o1[t]:sbf = 1)
%2: F
tau> valid (G(o1[t]:sbf = i1[t]:sbf) &&& G(o1[t]:sbf = 0)) ||| (-G(o1[t]:sbf = i1[t]:sbf) &&& -G(o1[t]:sbf = 0))
%2: F
```

The first says that the copier is not the constant-zero program. The second
says that copying entails `i1 = 1 -> o1 = 1`. The third says that no single
side of the union fits both inputs. The last says that the copier and the
constant-zero program are different sets. A verdict equal to the last entry
of the memory keeps its position, here `%2`. With values, the first and the
last read `sat { always o1[t]:sbf = i1[t]:sbf }:tau &
{ always o1[t]:sbf = 0 }:tau' != 0` (`T`) and
`sat { always o1[t]:sbf = i1[t]:sbf }:tau = { always o1[t]:sbf = 0 }:tau`
(`F`).

When several complements meet in one intersection, the compiled
specification adds a few hidden inputs `w_ps_u<j>`, which fix the
universe of inputs the complements are read over. A run feeds them and never
prints them. A program is outside `{ S }:tau` as soon as one input sequence
makes it break `S`. A program in `x | y` must meet one side for every input.
A disjunction of specifications lets it pick a side after reading the inputs.
When compiling a set expression without `^`, Tau first combines the
complemented literals of each union.
`-A ||| -B` becomes `-(A && B)` where the first complement stood.
For expressions with inputs, a complement gets one hidden output per input
stream, the prediction `w_ps<n>_d_<input>`, and the clause "if the inputs
follow the predictions from the value chosen before step 0 on, `S` fails".
A union gets one hidden output `w_ps<n>_b`, constant from before step 0,
that selects the side whose clauses hold. The compiled specification is
realizable exactly when the set has a program, and that is how `sat`,
`valid`, `realizable` and the comparisons of tau values decide it. The
hidden outputs belong to the system. A specification may not name them,
`ltl` names them first so that its trace can be read, and a run solves them
at every step and never prints them. At step 0 they read values the system
chose before it. Two
values are equal when the same programs are in both, for every value of the
samples that they read before step 0, whatever hidden streams their compilations add: equality holds up to the hidden streams.

With `set program-set-route runs` Tau first tries a game without
hidden streams or `ltlsynt`. For `A &&& -C1 &&& -C2` Tau asks whether `A` is realizable and, for each complement, some run
of a program of `A` breaks it. All these runs must agree on the constants
and the past chosen before step 0. So Tau plays the game of `A` once,
and searches one such run for `C1` and one for `C2`:

```tau
set program-set-route runs
# a program that copies i1, but not one that keeps o1 at 0
sat { always o1[t]:sbf = i1[t]:sbf }:tau & { always o1[t]:sbf = 0 }:tau' != 0
# result: T, the run where i1 is 1
```

What has no such game (a finite trace, a comparison of a fixed step with a
moving one, more intersections than `program-set-max-disjuncts`) is answered by
the compiled specification. With `streams`, the default, Tau searches the runs
too where only `ltlsynt` could decide that specification: where a value reads an
earlier step beside an input. With `both`, Tau tries both methods. It
uses the one verdict if only one succeeds. Conflicting verdicts give
an internal error. A run,
`explain` and `tau gen` always use the compiled specification, since they need
the program itself.

For a verdict Tau can distribute a union over an intersection. For
example, `(A ||| B) &&& C` has a program if either `A &&& C` or `B &&& C`
has one. Both use the inputs of the whole expression. A symmetric
difference splits into its two parts, `A` without `B` and `B` without `A`.
If no part gives a program and a part gives no verdict, the whole
compiled specification decides.

`program-set-max-disjuncts` (64 by default) is the most intersections a
union is distributed into; each is decided by itself. A specification
with more is compiled as a whole. A term of type `tau` with more is asked
one choice of its sets after the other. The sets of a choice that share an
output are asked together. Where these have no program, every choice with them
is settled at once. 0 never splits by this option. Tau can still test the
sides of a union separately and split independent operands.

Each member of the set fixes one value for each
uninterpreted constant at that depth. A constant has one value for the whole run; constants
that change with time, and one constant shared across depths of braces, are not supported.
A program in the union belongs to
one of the intersections with the same choices of constants. An expression
none of whose operands reads an input,
with no two complements in one intersection, is then decided as the plain
combination of the specifications: there `-` is the negation and `|||` the
disjunction. The inputs a session declares and no operand reads change no
answer, and cost nothing.

On infinite traces Tau can decide an intersection in parts that
share no output stream. Each part must be nonempty. So `-(always o1[t] = 0) &&& -(always o2[t] = 0)` asks two small
questions. Operands that share an uninterpreted constant, or a stream read
before step 0, stay together: its one value is the same for all of them.

An intersection that stays together is decided per group of output streams when
its operands allow it: at most one is complemented, none reads an uninterpreted
constant, each is a conjunction of `always` statements with no temporal operator
in their bodies, and every stream of them is read at step `t` (no lookback, no
fixed step, no time constraint). Every statement then starts at step 0, and
`always (A && B)` is `always A && always B`. The conjuncts are grouped by the
output streams they share; an input joins no group, and the conjuncts that write
no output make one group. For `X &&& -Y`, Tau looks for a group where a program
of X breaks Y. The other groups must still allow X. Each decision
uses the inputs of the whole expression. Two spellings of one value made of many independent parts are
compared so, with no decision over all their outputs at once. Over finite traces
the system ends the trace once for all the groups, and the intersection is
decided whole.

`sometimes χ` has one reading: the programs that reach `χ` whatever the
inputs do, which is `F χ` under the game. The programs with *some* input
sequence that reaches `χ` are `{ always !χ }:tau'`, written
`-(always !χ)` as a specification:
`realizable -(always ([t > 0] || i1[t]:sbf != 1))` is `T`.

On infinite traces Tau can check `X &&& -Y &&& -Z` by checking
`X &&& -Y` and `X &&& -Z` separately. Both must be nonempty. This split
requires that X read no past value or uninterpreted constant and that Y and Z
share none. A request for one strategy of the whole keeps the complements
together. No option changes the meaning of the operations. The former
option `ba-complement` is an unknown option.

`realizable`, `unrealizable`, `ltl`, `unrealizable_core` and `explain`
accept a specification with semantic operators. So do `run`, a
specification file and `tau gen`, which play the compiled specification.
Through the C++ API, `api::program_set_realizable` says whether a term of
type tau is nonzero, and `api::program_set_compile` gives the compiled
specification and the names of its hidden streams.

Pointwise revision can compare specifications by trace implication. When every trace
of `S1` satisfies `S2`, every program that realizes `S1` realizes `S2`, so
`{ S1 }:tau <= { S2 }:tau`; the converse does not hold. The pointwise revision
asks this for the steps to come, after any steps before
([Pointwise revision details](#pointwise-revision-details)).
`{ always o1[t]:sbf = 1 }:tau <= { always ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf) }:tau`
is `T`. Without the constraint it is `F`: after a past with `o1[-1] = 0` the right
one asks `o1[0] = 0`.

### A `-` before a term or a specification

`-term` is another operation than `-specification`: the opposite of a number, and the
complement of a set of programs. In case of ambiguity the `-` is that of the term, so
`-x = 0` is `(-x) = 0`. With parentheses, what stands in them decides:

| written                                 | read as                                              |
|-----------------------------------------|------------------------------------------------------|
| `-x = 0`, `-(x) = 0`, `-(x + y) = 0`    | `(-x) = 0`, `(-x) = 0`, `(-(x + y)) = 0`             |
| `-(x = 0)`, `-(x = 0) && y = 0`         | the complement of `x = 0`, of `x = 0 && y = 0`       |
| `-p(x) = 0`                             | `(-p(x)) = 0`                                        |
| `-p(x)`, `-p(x) && y = 0`               | the complement of `p(x)`, of `p(x) && y = 0`         |
| `g(x) := -f(x)`                         | a function: a definition holds no semantic operator  |
| `-G x = 0`, `-ex x x = 0`               | the complement of `G x = 0`, of `ex x x = 0`         |
| `-x & y`, `-x y`, `-xy`                 | `(-x) & y`                                           |
| `x -y`, `x - -y`                        | `x - y`, `x - (-y)`                                  |

What `-x` is depends on the type of `x`:

| type of `x`               | `-x`                                  | refused                             |
|---------------------------|---------------------------------------|-------------------------------------|
| `bv[n]`, `int[n]`         | `0 - x`                               | `-128:int[8]`, as 128 is no such number: write `{-128}` |
| `float[e,p]`, `f16`, ...  | `x` with the other sign, `-0.0` for `0.0` too |                             |
| `tau`                     | the complement, `x'`                  |                                     |
| `sbf`, `qlt` and the others | none                                | `-x`, as `x - y` is. The complement is `x'`; `qlt` and `str` have none |

A bare `1` is the top of its type and no number (see
[`0` and `1` in bitvectors](#0-and-1-in-bitvectors)), behind a `-` too: `-1` is refused at
`int[n]`, where it is written `{-1}`, is the number 1 at `bv[n]`, with a warning, and is `0`
at `tau`. On `qlt` a bare `1` is the number one, and a negative number stands in braces.
Elsewhere any other number needs none, as in `-5` and `-0.5`, but for the least number of
an `int[n]`, as `{-128}:int[8]`. A quantified term, a call
with a `fallback` and a variable with the name of a temporal operator stand in parentheses
behind a `-`, as in `-(fex x f(x))` and `-(G)`. Two `-` before a term do not touch: write
`- -x` or `-(-x)`, and `y - -x`. For a specification too, `- - S` is `S`. `<-` is always the
arrow of two formulas, so `x < -y` takes the space.

### Atomlessness and split streams

Type tau is atomless: every nonzero value `x` has a value `y` with
`0 < y < x`. `normalize all y:tau (y = 0 || ex x:tau (x != 0 && x < y))`
is `T`.

Tau first tries to split `x` by an output it already reads. It tries
up to four outputs in name order. For an output o of type B it tests
`x & { always o[t]:B = c }:tau` with 0 and 1, the algebra's own
split of 1 for an atomless type other than `tau`, and constants
of B named in x. It takes the first nonempty proper subset.
For example, `{ always o1[t]:sbf != 0 }:tau` can be split by
requiring `o1` to stay at 1.

Otherwise Tau uses a fresh output `o__split<n>`. It takes the least
available n among the formulas involved, including nested constants.

A constant inside the set can distinguish its members. For example,
`{ always o1[t]:sbf = <:c>:sbf }:tau` contains programs with `<:c> = 0`
and programs with `<:c> = 1`. Testing whether the first output is 0
gives a nonempty proper subset.
`solve x:tau != 0 && x < { always o1[t]:sbf = <:c>:sbf }:tau` gives a
value for `x` alone, keeping `<:c>` symbolic in the set.

On infinite traces the guard is `always o__split<n>[t]:tau = 0`. Over finite traces
(`ltl-semantics finite`) it is
`sometimes (o__split<n>[t]:tau = 0 && [t = 0])`, an obligation at step 0 alone,
which every trace has. The `always` guard is cheaper to decide over infinite
traces than an eventuality in every later value built from it.

The number `n` depends only on the formulas involved. It never depends on
what the session declared or read before, so a split is the same in every
session. Split streams are not hidden: they are outputs like any other, and
two values that differ on one are different elements, so
`{ always o1[t]:sbf = 0 }:tau = { always o1[t]:sbf = 0 && always o__split1[t]:tau = 0 }:tau`
is `F`. Streams form one namespace: an `o__split` stream is an ordinary
output stream, which a specification or a constant may name too, and a
value printed with one reads back as printed, naming the same stream
(unless the session declared that stream with another type). The hidden
streams Tau adds to decide a union or a complement (`w_ps...`), and the
data game's own, are never part of a value, and a text that names one is
refused.

Split streams appear in the values that `solve` and `run` print. Asked for a
nonzero value below `{ always o1[t]:sbf = 0 }:tau`, `solve` gives the part
of it outside the guard:

```
tau> solve x:tau != 0 && x < { always o1[t]:sbf = 0 }:tau
solution: {
	x := ({ always o1[t]:sbf = 0 }:tau & { always (o1[t]:sbf = 0 && o__split1[t]:tau = 0) }:tau')
}
```

These are the programs that keep `o1` at 0 and make `o__split1` nonzero at
some step, for some inputs. Over finite traces the guard in the second
constant asks for step 0 alone. A value that `solve` or `run` computes is
written as an expression over the constants it was computed from, each
written as few times as the laws of a Boolean algebra allow: `x & (x & y)'`
is written `x & y'`. No constant is replaced by another one, and none is
left out because a decision said that it changes nothing. A run of a
decreasing sequence
takes a new stream at each step:

```
tau> run G(o1[t]:tau != 0 && ([t > 0] -> o1[t]:tau < o1[t-1]:tau))

Execution step: 0
o1[0] := T

Execution step: 1
o1[1] := { always o__split1[t]:tau = 0 }:tau'

Execution step: 2
o1[2] := ({ always o__split1[t]:tau = 0 }:tau' & { always o__split1[t]:tau = 1 }:tau')

continue? [Enter]/[q]:
```

Step 0 is every program. Step 1 is the programs that make `o__split1`
nonzero at some step, for some inputs. Step 2 is those of them that also
make it other than 1 at some step. Each value is a nonempty proper part of
the one before. Step 3 takes a new stream, `o__split2`, since the value
before it is split no further by keeping `o__split1` at 0 or at 1. The
sequence never reaches 0.

### Parameters

Each specification has its own parameters, the uninterpreted constants
at its depth. The program chooses their values before the first input
and keeps them throughout the play. A semantic operator combines sets
over the same parameters. In a block, the choice belongs to the programs
in that set (see [Uninterpreted constants](#uninterpreted-constants)).

For example, `realizable always (i1[t]:sbf & <:c>:sbf = 0)` gives T by
choosing 0. The rest of the same specification can constrain that choice.
`realizable (always (i1[t]:sbf & <:c>:sbf = 0)) && <:c>:sbf != 0` gives F
because the input can be 1.
`realizable (always (i1[t]:sbf & <:c>:sbf = 0)) && <:c>:sbf = 0` gives T.

`n { always (i1[t]:sbf & <:c>:sbf = 0) }:tau != 0` gives T. The program
inside the block can choose 0. For the same reason
`realizable { always (i1[t]:sbf & <:c> = 0) }:tau != 0` gives T.
`realizable { always o1[t]:sbf = <:c> }:tau != 0` also gives T, since
a program can always write the value it chose. There is no option to
ask for every value of the parameter.

A C++ caller can supply values explicitly. `api::program_set_realizable(term, values)`
uses `program_set_with_values` to substitute them in the specifications of
the set expression before deciding it. This stops at values nested in a
literal. `program_set_compile` lists the
parameters (`parameters`, each with its name, its type and the constant to
key the value by). `ltl` names each parameter.

## **Satisfiability and execution**

### Satisfiability

A specification is satisfiable if one strategy meets it for every
input sequence. At each step the environment chooses the inputs first.
The strategy can use those inputs and the steps already played to
choose the outputs. It cannot depend on later inputs. This order of
the universal input and existential output quantifiers is called
*time-compatibility*.

By default the strategy must meet the specification on infinite traces.
On [finite traces](#finite-traces-ltlf) it must also choose an end.
A satisfiable specification can be executed indefinitely regardless of
the inputs given to it. What this version does not reach is listed under
[Known LTL limitations](#known-ltl-limitations).

For `G(o1[t] = i1[t] && ([t > 1] -> (i1[t-2] = 1 -> o2[t-1] = 1)))`
the order of the values used at a step after step 1 is
```
all i1[t-2] ex o2[t-1] all i1[t] ex o1[t] o1[t] = i1[t] && ( i1[t-2] = 1 -> o2[t-1] = 1 )
```

The inputs inside a `sometimes` are quantified in the same way: the
specification must reach the `sometimes` whatever the inputs do. So
`sometimes i1[t] = 1` is unsatisfiable, since the input can stay 0 at every
step, while `sometimes o1[t] = i1[t]` is satisfiable, since the output can
copy the input at the step it reads it. The programs with some input sequence
that reaches a goal are the complement `{ always i1[t] != 1 }:tau'`,
written `-(always i1[t] != 1)` as a specification (see [Program-level combination of specifications](#program-level-combination-of-specifications)).

The same holds for an input at a fixed step: a conjunct that pins an input
value is a demand on the environment, which can always choose another value.
`sat G(o1[t]:bv[8] = i1[t]:bv[8]) && i1[2]:bv[8] = {30}:bv[8]` is `F`. To fix a
value of a scenario, put it on an output stream instead:
`sat G(o1[t]:bv[8] = o9[t]:bv[8]) && o9[2]:bv[8] = {30}:bv[8]` is `T`. Writing
the pin as an assumption, `(G(i1[2] = …)) -> (…)`, makes it a condition on
the environment instead: the guarantees have to hold only on the runs where
the input takes that value.


A specification without a temporal operator that reads `t` is refused as too
open; no implicit `always` is read into it. Write the `always` yourself, with a
guard for any read back: `sat always ([t > 0] -> o1[t]:bv[2] > o1[t-1]:bv[2])`
is unsatisfiable (an output that must grow forever within a finite range).

Some shortcuts come before the procedures below, and none changes an
answer. A formula without a temporal operator (so one that reads streams
only at fixed steps) over an algebra whose solver
decides a whole query (bitvectors) is first asked of that solver once, with
every stream position read as a value of its own; for `realizable` only
when the formula reads no input, and not a closed formula where `all` and `ex`
alternate, whose independent parts are taken apart first. An unsatisfiable
answer is F at once: `sat o1[0]:bv[8] * {2}:bv[8] = {1}:bv[8]` is F without
the temporal pipeline, since twice a value is even. A satisfiable answer is
taken only when the formula reads no stream and no time constraint, as a
question over uninterpreted constants alone; otherwise that one query has
lost the link between the steps, and the pipeline decides. Then
`realizable` of a safety specification (an `always` with no `sometimes` and
no full LTL operator, no `always` nested in another, and not over finite
traces) asks its satisfiability first, and an unsatisfiable
one is F without synthesis. A formula that reads no input is realizable
exactly when it is satisfiable, since the system chooses the whole trace,
so when the realizability procedure gives it no verdict (a fixed step
under `F`, say), the verdict of `sat` is taken. A T taken from any of
these is self-checked as any other (`ltl-self-check-steps`).

For full LTL (`U`, `R`, `W`, `S`, `T`, nested temporal operators) the same
notion is realizability: `sat` and `realizable` decide it by one game, that of the
[direct fixpoint route](#direct-fixpoint-route) or, where the route leaves the
formula, of the [LTL pipeline](#realizability-algorithm), and agree in both
directions. So do they for a Boolean combination
of `always` and `sometimes` clauses that reads an input, such as
`(G i1[t] = 1) -> (G o1[t] = 1)`: a strategy may wait for the inputs before it
picks the disjunct it fulfils, so the disjuncts are not decided one by one.

Validity is not quantified over an environment but over traces: `valid φ`
holds when no trace violates φ. So whether *some* history of inputs and outputs
satisfies φ, which `sat φ` does not ask, is asked by `valid !φ`, whose `F` says that
one does: `sat always i1[t] = 0` is `F`, since no program keeps an input at 0, and
`valid !(always i1[t] = 0)` is `F` too, since the input can stay 0. `valid φ` is `unsat ! φ` with every input stream read
as an output, for `always`/`sometimes` specifications as well as for full LTL,
so that `valid φ` implies `sat φ`. For example `valid sometimes i1[t] = 1` is
F, since the input can stay 0 at every step, and `G (F i1[t] = 1)` is neither
valid nor satisfiable: the inputs can stay 0, and the system cannot make them 1.

A distant fixed step such as `[t = 100001]` or `o2[100000]` need not cost
one game position per step. The game represents a stretch of more than 64
steps that read alike by one repeated step. Working backwards from the end
of the stretch, the solver skips whole periods once the same winning
positions recur. This preserves the exact distance, including which steps
are odd and which are even. The same game can give the strategy for `run`.

Even with `ltl-fixpoint-route off`, the pipeline asks the game about a clause
of un-nested `always` and `sometimes` statements on infinite traces.

An `always` body that reads its own step alone, such as
`G([t > 100000] -> o1[t] = i1[t])`, can be checked at the fixed positions
and one step of each stretch between time constraints. This also applies
with inputs, arithmetic and uninterpreted constants.

For rules that define their outputs one by one, Tau can skip directly to a
distant guard, as in `[t > 19] -> o3[t] = o9[t-20]` beside
`o9[t] = i2[t]` over a type other than `tau`. Where a choice can leave a later step without a solution,
the game looks ahead. For example,
`run 1 step always (([t > 0] -> o1[t]:sbf = o1[t-1]) && ([t > 50] -> o1[t] = 1))`
writes 1 at step 0.

A decision answers T or F, or an error that names why it gives no verdict: a
refusal with its reason, the user's error, an internal error (an `ltlsynt`
that gives no verdict, say; see [Realizability
algorithm](#realizability-algorithm)), or the `time-limit` or `memory-limit`
of the command (see [Time and memory limits](#time-and-memory-limits)).
A data quantifier around a temporal operator that no rule decides gives
UNKNOWN, an error (see [Known LTL limitations](#known-ltl-limitations)).
With `normalize-timeout` set, a command that needs an elimination stopped
by it answers UNKNOWN too, naming that limit. A call of a function or predicate
that no definition applies to is not undecided but the user's error, which
every decision gives before it decides anything (see [Functions and
predicates](#functions-and-predicates)).
When one disjunct of a formula is satisfiable, the answer is still decided,
even if another disjunct is undecided. If all disjuncts are `F`, the formula can
still be `T`: `sat i1[0] = 0` and `sat i1[0] != 0` are `F`, and their disjunction is `T`.

The node table for `sbf` decision diagrams grows as needed.
The memory limit of the command, when set, also applies while building the diagram.

### Execution

We have talked about the execution of a Tau specification. Here we want to
explain in more detail what that means. In general, the execution of Tau specification
is about receiving values for the input streams from a source and to produce values
for the output streams in accordance with the specification.
In this fashion, a Tau specification is started at time step 0.
In each consecutive step the time step is incremented by 1. As a result, we get a
continuous timeline starting at 0 and ending at however far the specification has
been executed.

Take for a minimal example the specification `G o1[t] = i1[t]`,
saying that at each time step `t`, the input `i1` is equal to the output `o1`.
Executing this specification means to start at `t := 0`. Hence, in the first step
during execution we have `o1[0] = i1[0]`. The value for `i1[0]` is then requested,
let's call it `v`.
After the value is received, `i1[0]` is replaced with `v`, yielding `o1[0] = v`.
At this point the specification has as only stream the output `o1[0]` remaining and,
hence, can be passed to an internal solver
to get a value for `o1[0]`, matching the specification. In this case this is easy, since
it is immediate that `o1[0]` has to be `v` as well.
Outputting the result for `o1[0]` then concludes the first step of execution. We then move
to the next step being `t := 1`, which yields `o1[1] = i1[1]` for the specification. The steps
above are now repeated such that at the end of the step, the value for `o1[1]` is written.
In the same fashion execution can now be continued as long as desired.

For more complicated specifications the main steps stay the same:
1. Execution is started at `t := 0`
2. The inputs are requested (if present)
3. The outputs are produced according to the specification after the received inputs
have been plugged in
4. The time step `t` is incremented by 1 and execution continues from point 2. above

Tau checks whether it can meet the specification against all inputs.
Several programs may work. A run plays one of them, choosing outputs
that keep a winning continuation. The execution is fully deterministic: the same
program is always chosen for the same specification (see [The same answer in every run](docs/design/same_answer.md)).

Among the values that leave an answer, preferences in `output-prefer` come
first. The default order depends on the type.

* Every output that the specification names has a value at every step, even
  when nothing constrains it.
* The data game chooses string outputs first, shorter names first and ties
  in lexical order. Other outputs follow in lexical order (`o1`, `o10`, `o2`).
* Integers start at 0 and increase, then go from -1 downwards.
* `run 1 step G (o1[t]:bv[8] > {2}:bv[8])` writes 3, and
  `run 1 step G (o1[t]:int[8] < {0}:int[8])` writes -1.
  For a float type the whole numbers are tried up to 16, and down to
  -16, then values nearest to 0. `run 1 step G (o1[t]:f32 + o1[t]:f32 > {1.5}:f32)` writes
  1.0. Ties favor positive values. NaN comes last.
* A value leaves an answer when the specification can still be kept after it,
  whatever the inputs are. With a goal, such as `F`, it has to bring the goal
  nearer: a play that puts the goal off for ever is no answer.
* A `qlt` output takes the fraction with the smallest denominator, and of those
  the nearest to 0: between 0 and 1 it is 1/2.
* In a Boolean algebra Tau tries 0, then the least allowed value. Where
  there is no least, as for `o1[t]:sbf != 0`, it takes 1 if allowed.
  For the remaining choices see [Uninterpreted constants](#uninterpreted-constants).
* Strings have [a rule of their own](docs/design/strings.md). `u` takes, on the
  first alternative of the step's rules that has one, the greatest value those
  rules allow, else any value they allow, and `F`, no update, where no rule
  speaks of `u`.


## **Boolean functions**

One of the key ingredients of the Tau Language are Boolean functions built from
Boolean combinations of variables, streams and constants over some fixed atomless or
finite (the bitvectors `bv[n]`) Boolean algebra. In particular, each Boolean
function has a unique type being this chosen Boolean algebra.
They are given by the following grammar:

```
term => ("(" term ")") | (term "&" term) | term "'"
      | (term "^" term) | (term "|" term)
      | ("fall" variable ("," variable)* term)
      | ("fex"  variable ("," variable)* term)
      | function | constant | uninterpreted_constant
      | variable | stream_variable | "0" | "1"

```

where

* `term` stands for a well-formed subformula representing a Boolean function and the operators `&`, `'`,
`^` and `|` respectively stand for conjunction, negation, exclusive-or
and disjunction,
* `fall` and `fex` are the *functional* (term-level) universal and existential
quantifiers. Unlike `all` and `ex`, which build a formula, these build a Boolean
function: `fall x f` denotes the meet and `fex x f` the join of `f` over all
values of `x`. Over a Boolean body in an atomic formula, normalization evaluates them through Boole's
expansion: `fex x f` becomes `f[x:=0] | f[x:=1]` and `fall x f` becomes
`f[x:=0] & f[x:=1]`, innermost first. So it does over a call of a function that has
no definition, `fex x h:bf<sbf>[1->1](x)` is `h(0) | h(1)`, where the call is
read by the values of the function (see
[Functions and predicates](#functions-and-predicates)). The commands `dnf`,
`cnf` and `mnf` do so too, or report a type error. For a join or meet
over functions see [`ex` and `all` beside `fex` and `fall`](#ex-and-all-beside-fex-and-fall).
A body with arithmetic, a cast,
`min`/`max`, a call that holds `x` over a type with arithmetic, or a quantifier that
remains keeps the functional quantifier as an atomic term. Over
bitvectors the solver decides such a term bit
by bit: bit `i` of `fex x f` is 1 when some value of `x` makes bit `i` of `f` 1,
and bit `i` of `fall x f` is 1 when every value does. So `(fex x (x + y:bv[4])) = 0`
is unsatisfiable, since `x + y` takes every value as `x` does. A decision
applies definitions first. It refuses an unresolved free call
(see [Functions and predicates](#functions-and-predicates)),
* the conjunction operator `&` may be omitted between two operands, so `x y`,
and with `charvar` on (the default) `xy`, is the same as `x & y`,
* `function` is the non-terminal symbol used to incorporate function definitions (see the subsection
[Functions and Predicates](#functions-and-predicates)),
* `constant` stands for an element from an available Boolean algebra. The type of the constant
determines the type of the Boolean function (see subsection [Constants](#constants) for details).
* `uninterpreted_constant` names an element, a function or an operator.
A quantifier cannot bind it (see [Uninterpreted constants](#uninterpreted-constants)). Its syntax is as follows:

```
uninterpreted_constant => "<" [name] ":" name ">"
```

* `variable` is a variable over the fixed Boolean algebra (see subsection
[Variables and uninterpreted constants](#variables-and-uninterpreted-constants)
for details),
* `stream_variable` represents an input or output
stream. The type of a stream also determines the type of the Boolean function
(see also subsection [Streams](#streams)) and
* `0` and `1` stand for the bottom and top element in the fixed Boolean
algebra. For a bitvector type they are the all-zeros and the **all-ones**
vector, so `1:bv[8]` is `255`, not the number one (see
[`0` and `1` in bitvectors](#0-and-1-in-bitvectors)).

The order of the operations is the following (from higher precedence
to lower): `'` > `&` > `^` > `|` > `fex ... ...` > `fall ... ...`.
The full ordering including the bitvector operators is given in the section
[Bitvectors](#bitvectors) below.

If no type information is present within a Boolean function, it is given the
type `tau`, a countable atomless Boolean algebra (all such Boolean algebras are
isomorphic): `solve x & y | z = 0` prints its solution as constants of type `tau`.

In a `solve` command, a free capture such as `$a` in a Boolean term stands
for one value shared by all its free occurrences. The solver chooses this
value and reports only the ordinary variables. In
`solve x:sbf = $a && $a = 0`, both equalities concern the same element of
`sbf`, so the answer assigns zero to `x`. An explicit type on the zero must
agree with the type of the other equality.

For example, the following is a valid Boolean function of general type:

```
(x & y | (z ^ 0))
```

where `x`, `y` and `z` are variables.

## **Quantifiers over Boolean functions**

`ex` and `all` also range over Boolean functions. A variable stands for a
function when it is applied to arguments:

```
sat ex f all x f(x):sbf = x'
valid all f ex g all x, y f(x,y):sbf <= g(x,y)
```

Both answer `T`. The first asks for a function that gives the complement of its
argument. The second says that above every function of two arguments there is
one, equal to it or greater at all arguments.

### What the functions are

A Boolean function of k arguments over a Boolean algebra B is built from its
arguments, elements of B and the operations `&`, `|` and `'`. It is fixed by its
2^k values at the arguments 0 and 1:

```
f(x) = f(1) & x | f(0) & x'
```

Holding z fixed, `f(x, z) ^ f(x', z)` equals `f(0, z) ^ f(1, z)`.
The same rule holds for `&` and `|`.

Over `bv[8]`,
`f(0) = 0` leaves `f(x) = f(1) & x`, and the value at `{5}` has no bit that 5
does not have:

| Command | Answer |
|---|---|
| `sat ex f:bf<bv[8]>[1->1] (f(0) = 0 && f({5}:bv[8]) = {4}:bv[8])` | `T` |
| `sat ex f:bf<bv[8]>[1->1] (f(0) = 0 && f({5}:bv[8]) = {7}:bv[8])` | `F` |

### Types

In `bf<B>[n->k]`, B is the algebra, n the number of arguments and k the
number of values. For example, `bf<sbf>[2->1]` takes two elements of `sbf` and
returns one. With more than one value it is a [transformation](#transformations).
You can omit the algebra or the brackets of a function with one value when
applications and comparisons determine them.

| Type | Functions |
|---|---|
| `bf` | Boolean functions, the number of arguments and the algebra read from the formula |
| `bf[2->1]` | of two arguments |
| `bf<sbf>`, `bf<bv[8]>[2->1]` | with arguments and values in the algebra named |
| `bf<bf<sbf>[1->1]>[1->1]` | whose arguments and values are functions themselves |
| `bf<sbf>[2->3]` | of two arguments with three values, see [Transformations](#transformations) |
| `sbf[2]` | of two arguments in `sbf`, with the values 0 and 1 at the arguments 0 and 1 |
| `bf<sbf[1]>[1->1]` | over the finite algebra `sbf[1]`, whose four elements are 0, 1, `{x1}:sbf` and `{x1'}:sbf` |
| `sbf` | an element of `sbf` with any letters, see below |

`bf` and `sbf` differ in the values at 0 and 1: `f(0)` is any element for
`f:bf<sbf>[1->1]`, and 0 or 1 for `f:sbf[1]`. What cannot be read from the formula has
to be written, as in `ex f:bf<sbf>[2->1]` or after an application, as in
`f(x, y):sbf`: a command is refused when nothing gives the
number of arguments of a function or its algebra. A function variable has
no default algebra. Untyped elements default to `tau`. They can supply
that type when [normalizing an unresolved call](#functions-and-predicates). Refused
as well is a function that is applied to different numbers of arguments, compared
with an element, or written with a type other than the one it is bound with. A
declared type stands for its definition here as well: with `type A = sbf`,
`ex f:bf<A>[1->1]` is `ex f:bf<sbf>[1->1]`. A function takes elements of one algebra, and
a [tuple](#tuples) as an argument counts as its members, in their order.

An application with arguments uses the name bound by the quantifier.
`f(0)` below `ex f` applies this f, also when there is a definition of the same name.
Under `ex f:bv[2]` a call with arguments returns the word chosen for f.
An empty pair of parentheses always calls a definition. This holds
also when a parameter has its name. For example, after `c():sbf := 0`
and `p(c:sbf) := c() = c(0) && c(1) = 1`, `sat p({x1}:sbf)` gives `T`.
Here `c()` is 0 and `c(0)` and `c(1)` apply the argument of `p`.

Free names follow the same rule for functions and elements.
`n` and `qelim` leave them free, `solve` gives
them values, and a command that decides a formula refuses it and names them all.
For example, `sat f:bf<tau>[1->1](x) = f(f(x))` names both `f` and `x`.

### Applying a function

The arguments go by their place. An argument is any term of the algebra, also one
with functions in it, as in `f(f(x))`. In a constant of type `sbf` the letters
`x1`, `x2`, ... are the first, second, ... argument:

```
valid all f:sbf[2] (f = {x1 x2'}:sbf -> (all x, y f(x,y) = x & y'))
```

A definition that gives a constant stands for this constant: with
`h() := {x1}:sbf`, the formula `f = h()` says the same as `f = {x1}:sbf`.

Write the argument next to the function. A space in `f (0)` is an
error. A function given by a term can take an argument too.
`(f | g)(x)` is `f(x) | g(x)`. Both `f'(x)` and `(f)(x)'` give
`(f(x))'`. In `f(g)(0)` the function `f(g)` is applied to 0.
A name in the argument keeps its outer meaning. For example,
`(fex x f)(x)` is `f(x)`. For ordinary element names `(x)(y)`
is a product.

Parentheses touching a typed name or a named constant start an application.
`x:bv[8](y)` gives the word `x`. Write `x:bv[8] & (y)` for the
product. A space as in `x:bv[8] (y)` also gives the product.
With parentheses around the name, `(x:bv[8])(y)` is a product
and `(x:sbf)(y)` applies the element.

A term touching `(0)` is always read as an application. Tau refuses
`(x | y)(0)` when `x` and `y` are elements. Write `(x | y) & 0` for
the product. When `f` and `g` are functions, `(f | g)(0)` gives
`f(0) | g(0)`.

An element of type `sbf` without a number can be applied as well. This works
the same for a variable and for a constant such as `<:c>:sbf`. Each call
replaces the letters `x1`, ..., `xk` simultaneously by its k arguments.
The other letters keep their values. A bare name gives the whole element.
For example, if the element is `{x1}:sbf`, its values at 0 and 1 differ.
For every element f, `f(0)` is independent of `x1`. In an algebra without
letters, such as `bv[8]`, the element gives itself at every argument.

| Command | Answer |
|---|---|
| `sat ex f:sbf (f(0) \| f(1)) = {x2}:sbf` | `T` |
| `sat ex f:sbf f(0) = {x1}:sbf` | `F` |
| `sat <:c>:sbf(0) = {x1}:sbf` | `F` |
| `valid <:c>:sbf(1) = <:c>:sbf(0)` | `F` |
| `sat ex f:bf<sbf>[1->1] f(0) = {x1}:sbf` | `T` |

For a free element, write the type on the first application, as in
`a:sbf(0) = a(1)`. This asks whether replacing `x1` by 0 and by 1 gives the
same value. You can use the answer of `qelim` as a formula. When two
conditions on a free element supply different numbers of arguments,
the remaining letters keep their values. For example, `a:sbf(0)` has the
same value as `a:sbf(0, {x2}:sbf)`.

The same rule applies to a parameter of a definition and to a variable
bound by `ex`, `all`, `fex` or `fall`. In
`p(a:sbf) := a(0) = 0`, all three spellings `a(0)`, `a:sbf(0)` and `(a:sbf)(0)`
give the value at 0, also where `a` has a definition. For a free name that has
a definition, `a(0)` is its call, and the other two are refused. Without the type,
`(a)(0)` is refused. Where a stream or a member of a tuple is an element, write the type at each
application, as in `o1[t]:sbf(0, 1) = 0` and `x.a:sbf(0) = x.a:sbf(1)`.
Tau reads the member name whole before the parenthesis. A member
that is a function of one argument needs no type at the call. For example,
`sat type K = {a:bf<sbf>[1->1], ag:bf<sbf>[1->1]}. ex X:K (X.ag(1) = 1 && X.ag(0) = 0 && X.a(1) = 0)`
gives `T`. The identity for `ag` and zero for `a` will do. If `ab` is an
element, `x.ab(y)` is the product `x.ab & y`. For the product of `x.a`
and `b(y)` write `x.a & b(y)`.

| Command | Condition or answer |
|---|---|
| `qelim ex f:sbf f(0) = a` | `a:sbf(0) = a(1)` |
| `qelim ex f:sbf (f(0) = a && f(1) = b)` | `a:sbf(0) = a(1) && b:sbf(0) = b(1)` |
| `realizable always ex f:sbf (f(0) = o1[t]:sbf && f(1) = i1[t]:sbf)` | `F` |
| `realizable always ex f:sbf f(i1[t]:sbf) = o1[t]:sbf` | `T` |

A stream can carry any element of its algebra. In the third row the input
can carry `{x1}:sbf`. In the last row the output can copy the input.

### Transformations

`f:bf<B>[n->k]` with k > 1 is k Boolean functions of n arguments with one name, a
transformation. Write its algebra explicitly. Its value `f(x, y)` is a
[tuple](#tuples) of k values, compared by position. Two transformations are
equal when their values agree at every argument. As an argument the tuple
counts as k arguments, so `g(f(x, y))` is composition.

| Command | Answer |
|---|---|
| `sat ex f:bf<sbf>[2->2] all x, y f(x, y) = (y, x)` | `T` |
| `sat ex f:bf<sbf>[2->2] (f(0, 0) = (0, 1) && f(0, 0) = (1, 1))` | `F` |
| `valid all g:bf<sbf>[2->1] ex f:bf<sbf>[2->2] all x, y g(f(x, y)) = g(y, x)` | `T` |
| `valid all f:bf<sbf>[2->2] all g:bf<sbf>[2->2] (f = g <-> (all x, y f(x, y) = g(x, y)))` | `T` |

A number of arguments or members that does not fit is refused with both numbers:
`sat ex f:bf<sbf>[2->2] f(0) = (0, 1)` says that f takes 2 arguments and is applied
to 1. An answer that keeps a free transformation f names its functions `f.r1`, ...,
`f.rk`, each with its type.

### `ex` and `all` beside `fex` and `fall`

`ex` and `all` give a formula. `fex` and `fall` give a term, the join
or meet of the values of the body. Either pair can bind an element
or a function. Write the function type to take a join or meet over
functions. For example,
`valid all x,y:sbf (fex f:bf<sbf>[1->1] (f(x) & f(y)')) = (x ^ y)`
gives `T`.

These two commands also give `T`.

```
valid all f:bf<sbf>[1->1] (f(0) & f(1) = fall x f(x))
valid all f:bf<sbf>[1->1] ((all x f(x) = 0) <-> (fex x f(x)) = 0)
```

A join can also range over applied elements.
`valid (fex x:sbf (x(0) ^ x(1))) = 1` gives `T`.
The element `{x1}:sbf` has value 0 at 0 and 1 at 1, so it contributes
1 to the join.

### Comparing functions

Two functions are equal if they agree at every argument. They differ
if they disagree at **one or more** arguments. For order comparisons
`f <= g` means `all x f(x) <= g(x)`, and likewise for `f < g`. So `f < g` says more than
`f <= g && f != g`, which allows equal values at some arguments: for `f(x) = 0`
and `g(x) = x`, `f <= g` holds and `f < g` does not, since `x` can be 0. A
constant of the algebra stands for a constant function.

The values are compared as elsewhere, so functions with bitvector values are
compared as unsigned numbers at every argument. The order of the Boolean algebra
is another one, written `f & g' = 0`. It is the stronger one: the number 1 is
less than 2, but `{1}:bv[2] & {2}:bv[2]'` is not 0.

| Command | Answer |
|---|---|
| `valid all f:bf<bv[2]>[1->1] all g:bf<bv[2]>[1->1] (f & g' = 0 -> f <= g)` | `T` |
| `valid all f:bf<bv[2]>[1->1] all g:bf<bv[2]>[1->1] (f <= g -> f & g' = 0)` | `F` |

### Examples

| Command | Answer |
|---|---|
| `valid all f:bf<sbf>[2->1] ex g f <= g` | `T` |
| `valid all f:bf<sbf>[1->1] ex g f < g` | `F` |
| `sat ex f:bf<sbf>[1->1] all x f(x) != x` | `T` |
| `valid all f:bf<sbf>[1->1] ex x f(x) = x` | `F` |
| `sat ex f:bf<sbf>[1->1] (f(0) = f(1) && (all x, y (f(x) = f(y) -> x = y)))` | `F` |

A formula with free variables gives the condition on them. `n` and `qelim`
eliminate the quantified function.

| Command | Result |
|---|---|
| `n ex f:bf<sbf>[1->1] (f(a) = 0 && f(b) = 1)` | `a:sbf^b' = 0`, that is `b = a'` |
| `n all f:bf<sbf>[1->1] (f(a) = 0 -> f(b) = 0)` | `a:sbf^b = 0`, that is `a = b` |

When the function is free, its calls can remain in the answer. For example,
`n f:bf<sbf>[1->1](x) = f(x)` gives `T`, while `qelim ex x:sbf f:bf<sbf>[1->1](x) = 0`
gives the condition `f:bf<sbf>[1->1](0) & f(1) = 0`. The first call gives the type
of `f` for the whole formula. The result can be typed again, given to `solve`
or preceded by `ex f`. Comparing functions as in `n f:bf<sbf>[1->1] = g` compares
their values at every argument.

### `solve`

`solve` gives values to what is free in its argument, to the variables and to the
functions. An unbound name with no definition, used as a term with
arguments, is a free function. This requires at least one argument
and no index or `fallback`. An undefined predicate is refused.
The value of a free function is printed like a definition, with the
arguments `x1`, `x2`, .... For example, `solve all x:sbf f(x) = x'` prints

```
solution: {
	f(x1) := x1'
}
```

| Command | Value |
|---|---|
| `solve all x, y f(x,y):sbf = x & y'` | `f(x1, x2) := x1 x2'` |
| `solve f({1}:bv[2]) = {2}:bv[2]` | `f(x1) := { 2 }:bv[2] x1'` |
| `solve f:bf<sbf>[1->1](0) = 1 && (all x f(x) = 0)` | no solution |
| `solve f:sbf = f && f(0) = {p}:sbf && f(1) = 0` | `f := { p x1' }:sbf` |

The number of arguments and the algebra are read from the formula, or written, as
under a quantifier: at an application, `f(0):sbf`, or on the function itself,
`f:bf<sbf>[1->1](0)`. The same holds for several arguments, as in `f(x, y):sbf`,
`f:bf<sbf>[2->1](x, y)` or `f:bf<sbf>[2->1] = g`, and both can stand together, as in
`f:bf<sbf>[1->1](0):sbf`. When nothing says the algebra, as in `solve f(0) = 1`, the
command is refused and says what to write.

What `ex` or `all` binds is not solved for, a function as little as an element:

| Command | Value |
|---|---|
| `solve (all x:sbf f(x) = x') && y = f(0)` | `y := { 1 }:sbf` and `f(x1) := x1'` |
| `solve ex f:bf<sbf>[1->1] all x:sbf (f(x) = x' && y = f(0))` | `y := { 1 }:sbf` alone |
| `solve ex f:bf<sbf>[1->1] f(0) = 1` | nothing to solve for: `solution: { }` |

A name that has a definition is called and not solved for: after
`h(x:sbf) := x'`, `solve all x:sbf f(x) = h(x)` gives `f` alone. A free function in
the body of a definition is solved for as if it stood in the argument.

When the values of a function are functions, their arguments are numbered after its
own. Each value is put back into the formula and checked before it is printed.

In the value of a function, what stands in braces is an element of the algebra:
`f(x1) := { p }:sbf x1'` is the element `p` at 0. Letters that `solve` makes up are
named `y1`, `y2`, ...; a letter `x1` stands in braces only when a constant of the
formula has it, and it is that letter and not the argument. An applied variable of
type `sbf` without a number is an element itself, so its value is one constant, in
which `x1`, `x2`, ... are the arguments.

The options `--min` and `--max` are not available with functions.

### One function for all steps

`ex f always` chooses one function for the whole trace. Different
traces can have different functions. In `always ex f` the choice
can also depend on the step. For a function of one argument over `sbf`, choosing it
once means choosing two elements once, its values at 0 and 1.

```
realizable ex f:bf<sbf>[1->1] always f(i1[t]:sbf) = o1[t]:sbf
realizable ex b0:sbf ex b1:sbf always (i1[t]:sbf b1 | i1[t]' b0) = o1[t]:sbf
```

Both answers are `T`. Adding `o1[t] != i1[t]` still gives `T`.
Replacing the output with a second independent input gives `F`.

A [transformation](#transformations) is chosen once in the same way:

```
realizable ex f:bf<sbf>[2->2] always f(i1[t]:sbf, i2[t]:sbf) = (o1[t]:sbf, o2[t]:sbf)
realizable ex f:bf<sbf>[1->2] always f(i1[t]:sbf) = (o1[t]:sbf, i2[t]:sbf)
```

The answers are `T` and `F` respectively.

### A function given to a definition

A parameter of a definition can be a function. The head writes its type, and a call
gives a function by its name:

```
thrice(f:bf<sbf>[1->1]) := all x f(f(f(x))) = f(x).
inverse(f:bf<sbf>[1->1], g:bf<sbf>[1->1]) := all x (g(f(x)) = x && f(g(x)) = x).
```

A call means the body with the given functions in place of the parameters:

| Command | Answer |
|---|---|
| `valid all g:bf<sbf>[1->1] thrice(g)` | `T` |
| `sat ex g:bf<sbf>[1->1] (inverse(g, g) && g(0) = 1)` | `T` |
| `sat all f:bf<sbf>[1->1] ex g:bf<sbf>[1->1] inverse(f, g)` | `F` |

A parameter without a type of functions is an element. A call with an element where
a function is taken is refused, and so is a call with a function over another algebra
or with another number of arguments. For this, `bf<bf<sbf>[1->1]>[1->1]` has two
arguments, and `bf<sbf[2]>[1->1]` has the three of `sbf[3]`. A function bound without a type gets the type in the head:
`sat ex g thrice(g)`. A term is given a name first: for `thrice(f | g)` write
`ex h:bf<sbf>[1->1] (h = f | g && thrice(h))`. A definition can take a
[transformation](#transformations) in the same way.

### Constants of function type

`<:c>:bf<sbf>[1->1]` denotes one function. Each program chooses it
once, including calls inside definitions and reads at different
steps. The [rule for constants](#uninterpreted-constants) applies at
each depth. Two rules used together at one depth cannot give `<:c>`
both `bf<sbf>[1->1]` and `sbf[1]`, or use it as both a hemi and a function.

Write the arguments in order, as in `<:c>:bf<sbf>[2->1](0,1)`.
The type can stand on another occurrence, including in the caller of a
rule that writes `<:c>(x)`. For an element constant, each call
[applies the same chosen element](#applying-a-function).
Write `<:c> & x` for the product.

| Command | Answer |
|---|---|
| `sat <:c>:bf<sbf>[1->1](0) = 0` | `T` |
| `valid <:c>:bf<sbf>[1->1](0) = 0` | `F` |
| `sat <:c>:bf<sbf>[1->1] = <:d>:bf<sbf>[1->1]` | `T` |

The zero function witnesses the first row. The one function refutes the
second. In the last row the two names can denote the same function.
In `solve <:c>:bf<sbf>[1->1](0) = {a}:sbf`, a solution can use the letter
`x1` for the argument, as in `{a & x1'}:sbf`.

### Streams of functions

A stream can hold a function, so a specification can keep a function from step
to step and change it.
Write the type in a declaration or at every read. For example, after
`o1:bf<sbf>[1->1] := out console` the question
`sat (o1[0](0) = 0) && (o1[1](0) = 1)` gives `T`. The two steps can
have different functions.

Without arguments the stream names the whole function. Comparing it with
0 sets every entry to 0. For example, `o1[0]:bf<bv[1]>[4->1] = 0`
sets all 16 entries at step 0. With `iMap : bf<bv[1]>[4->1] := in console`
the program can copy a whole function at the same step. It cannot predict
the next one.

| Command | Answer |
|---|---|
| `sat o1[1]:bf<bv[1]>[4->1] = iMap[1]` | `T` |
| `sat o1[1]:bf<bv[1]>[4->1] = iMap[2]` | `F` |

Here `o1` starts empty and records the inputs seen from step 1 on.

```
tau> run 4 steps (all k:bv[1] o1[0]:bf<bv[1]>[1->1](k) = 0) && (always ([t > 0] -> (all k:bv[1] (o1[t]:bf<bv[1]>[1->1](k) = 1 <-> (o1[t-1]:bf<bv[1]>[1->1](k) = 1 || k = i1[t]:bv[1])))))
```

Each entry has a stream of its own. `o1.b0` is the value at 0 and
`o1.b1` the value at 1. Give 0, 1 and 0 at steps 1, 2 and 3.
The two entries start at 0. At step 1 only `o1.b0` is 1. At steps
2 and 3 both are 1. For a function with two arguments `o1.b01` is the
entry at (0, 1).

A declared output writes the whole function on one line. As soon as
the specification or an update names one entry, all are outputs.
An entry that nothing names is 0. An update can read that 0.
For example, after `o1 : bf<bv[1]>[1->1] := out console`,
`run 1 step o1[0](0) = 1` writes `o1[0] := { b0: "1", b1: "0" }`.
Without the declaration, `run 1 step o1[0]:bf<bv[1]>[1->1](0) = 1`
writes only `o1.b0[0] := 1`. An update finds
[no value](#steps-without-a-value) for the other entry there.

A function with n arguments has 2^n such streams, so this is a way for
small functions, of about four arguments. With more, a question can take
very long.

### What is not supported

The arguments and results must belong to a Boolean algebra. Tau refuses
definitions whose values are functions. A stream declaration needs the
algebra and the number of arguments of the function. Tau refuses
operations between tuples too, such as `f(x) & g(x)` for transformations f and g:
only `=` and `!=` take tuples.

### How it is decided

Tau reduces function quantifiers to conditions on elements. In
`bf<B>[n->k]` both positive counts must fit the parser's count range.
There is no separate small limit on arity. Full expansion can require
2^n values per component. An argument equal to 0 or 1 fixes one bit of the
index of an entry. Repeated arguments share a choice of bit. A call at zeros and
ones needs just one value per component. Tau can also use shorter routes.

* For some equations and blocks of quantifiers it names only the values needed.
* It can use Boole's expansion for a variable in at most one inequation.
* Linux builds with cvc5 can try a SAT solver on eligible closed sentences
  over finite algebras within a budget before expanding.

What takes time is mostly the number of arguments and the number of alternations
between `ex` and `all`.

## **Operators between Boolean algebras**

An operator maps one Boolean algebra to another or to itself.
Its kind says which operations it keeps. For example, the map
sending a set of employees to the people who supervise at least one
of them keeps the empty set and unions. `ex` and `all` range over operators, and a constant can be one:

```
sat ex r:hemi<sbf,sbf> (r({p}:sbf) = {q}:sbf && r({p'}:sbf) = {s}:sbf && r(1) = 1)
sat <:boss>:hemi<sbf,sbf>(<:sales> | <:support>) != <:boss>(<:sales>) | <:boss>(<:support>)
```

Both answer `F`. A hemi keeps unions. The first question asks for
incompatible images of two parts and their union. The second asks
for an exception to the union rule.

### The kinds

An operator `h` from A to C is a map from the elements of A to those of C with the
properties of its kind:

| Type | What `h` keeps | Example |
|---|---|---|
| `hemi<A,C>` | `h(0) = 0`, `h(x \| y) = h(x) \| h(y)` | who has a report in `x`; over `bv[8]`, `x << {1}` |
| `hom<A,C>` | all operations: `h(1) = 1` and `h(x') = h(x)'` as well | a renaming; over `bv[8]`, a rotation |
| `xhemi<A,C>` | `h(0) = 0`, `h(x ^ y) = h(x) ^ h(y)` | over `bv[8]`, a parity or a CRC |
| `gh<A,C>` | on functions: all operations and the constants | putting functions in the place of the arguments |
| `lh<A,C>` | on functions: `h(0) = 0`, `\|`, and a constant factor, `h(c & f) = c & h(f)` | the values reached along a relation of arguments |

`ex h:hemi<A,C>` means some map of this kind, any one, and `all h:hemi<A,C>` all of
them. A hemimorphism, the first kind, need not keep `&` or `'`; what follows from
the two equations alone is that a larger argument has a larger value.

A and C can be `sbf`, `tau`, `bv[n]`, `qint` and the function types `bf<..>[k->1]` and
`sbf[k]`. They can differ, as in `hemi<bv[4],sbf>`. They may be left out where the
formula tells them, as in `ex h:hemi h(x:sbf) = y:bv[4]`; an operator whose algebras
nothing tells is refused, and after `overflow off` they have to be written. The values
of `int[n]` and `float[e,p]` are numbers: take `bv[n]` for their bits. A declared type
stands for its definition here as well: with `type A = sbf`, `ex h:hemi<A,bv[4]>` is
`ex h:hemi<sbf,bv[4]>`. The only thing one does with an operator is to apply it to
one argument, and `h(g(x))` is what two do one after the other. The parenthesis follows
without a space.

A type belongs to the one name it stands at. In `all h, g:hemi<A,C>` only `g` is an operator, and
`h` takes its type from its calls, as a Boolean function. Write `all h:hemi<A,C>, g:hemi<A,C>`.

Over `bv[n]` the union is the bitwise "or", and `<=` is the order of numbers. That
`a` is a part of `b` is written `a & b' = 0` there. On the other algebras `a <= b`
says the same.

### An operator that is a constant

Each program chooses the operator `<:r>` once, before the first input.
For a specification using it directly, `sat` asks for some operator and
`valid` for all. Write its type at least once in the command.

| Command | Answer |
|---|---|
| `sat <:a>:sbf <= <:r>:hemi<sbf,sbf>(<:b>:sbf) && <:a> & <:b> = 0 && <:a> != 0` | `T` |
| `sat <:a>:sbf <= <:r>:hemi<sbf,sbf>(<:b>:sbf) && <:a> & <:r>(<:b>) = 0 && <:a> != 0` | `F` |
| `valid <:r>:hom<sbf,sbf>(<:a>:sbf & <:b>:sbf) = <:r>(<:a>) & <:r>(<:b>)` | `T` |

This is how a description logic is written: a class is an element, a role a constant
of type `hemi`, "has some `r` in `x`" is `<:r>(x)`, "has all its `r` in `x`" is
`<:r>(x')'`, and "every `a` is a `b`" is `a <= b`.

An intersection needs one program with one choice of operator, even
if one operand is complemented. Two separate nonemptiness tests can
use different programs. See [Uninterpreted constants](#uninterpreted-constants).

| Command | Answer |
|---|---|
| `sat { <:r>:hemi<sbf,sbf>(1) = 0 }:tau & { <:r>:hemi<sbf,sbf>({p}:sbf) = 0 }:tau' != 0` | `F` |
| `sat { <:r>:hemi<sbf,sbf>(1) = 0 }:tau != 0 && { <:r>:hemi<sbf,sbf>({p}:sbf) = 0 }:tau' != 0` | `T` |

The first row needs one map for both blocks. The two tests in the
second row can use different maps.

An update is a value at its own depth until it is applied. Its operator
must then agree with every choice the run has already made at that name.

A definition can apply a constant operator on one element algebra.
A predicate can also use images from `bv[n]` in a
different element algebra. After
`J(x:sbf) := <:r>:hemi<sbf,sbf>(x) = x`, the question `sat J({p}:sbf)`
gives `T`. The identity fixes every element.

Calls at different indices of a recurrence use the same operator.
Fixed arguments reuse their images. On `bv[n]` the images of
the individual bits determine the operator, so Tau can compare rounds
for each choice of those images. On an infinite domain a step that
applies the operator to the previous result can need new images forever.
For a step on the same arguments Tau can sometimes prove that the
comparisons in the question stay true or stay false from the first
successor on. If Tau cannot establish an answer it asks for an index.

An argument can change at every step while the operator stays fixed.
For example, after `J(x:sbf) := <:r>:hemi<sbf,sbf>(x) = 0`,
`sat G J(i1[t]:sbf)` gives `T`. The zero map works for every input.
`valid G J(i1[t]:sbf)` gives `F`. Identity sends input 1 to 1.

A run can play with one map. The value `this[t]` must describe all
maps that meet the rule. For a changing argument, give a finite domain
or a guard at the same step that limits the argument to fixed values,
such as `o1[t] = {p}:sbf`. Without one, a rule that reads `this` or
passes such a reader to `u` is refused before the first step, and the
message names the operator. An update that brings such a reader is
refused for the same reason. The
same rule applies when the argument and result have different element
types. A quoted image keeps both types.

Two statements can share such a constant though neither says what it is, also under
temporal operators. Each of these two is realizable, their conjunction is not:

```
always o1[t]:sbf <= <:boss>:hemi<sbf,sbf>(<:sales>:sbf | <:support>:sbf)
(always (o1[t]:sbf & <:boss>:hemi<sbf,sbf>(<:sales>:sbf) = 0 && o1[t] & <:boss>(<:support>:sbf) = 0)) && (sometimes o1[t] != 0)
```

The prime in `<:c>(x)'` complements the value of the call for elements,
functions and operators alike.

### Operators that are written

An operator can be given by what it does to blocks. The value of
`hemi(p -> a, q -> b)` at `x` is the union of the `a` and `b` whose block, `p` or `q`,
meets `x`:

| Command | Answer |
|---|---|
| `valid hemi({p}:sbf -> {a}:sbf, {q}:sbf -> {b}:sbf)({p & q'}:sbf) = {a}:sbf` | `T` |
| `valid all x:bv[2] hemi({#b01}:bv[2] -> {#b10}:bv[2])(x) = (x << {1}:bv[2])` | `T` |

`solve` can show a constant hemimorphism by its blocks. For example,
`solve <:h>:hemi<sbf,sbf>({p}:sbf) = {q}:sbf` gives an operator
`hemi({p}:sbf -> {q}:sbf)` that can be used in another formula.

An indexed term recurrence can use a written operator with constant
blocks. A definition can give the operator a name. This one rounds up
to the classes `{p}` and `{p'}`.

```
J(x) := hemi({p}:sbf -> {p}:sbf, {p'}:sbf -> {p'}:sbf)(x)
valid all x:sbf (x <= J(x) && J(J(x)) = J(x))
```

It answers `T`. A `gh` is written as the functions it puts in the place of the
arguments `x1`, `x2`, .... An `lh` is written as a relation, a function of the
argument and then of the result. In a constant only the letters of the arguments
are replaced, and the others stay: every `s:gh<bf<sbf>[1->1],bf<sbf>[1->1]>` gives
`{x3}` at `{x3}`. An `lh` between `sbf[k]` and `sbf[m]` relates their points, so it
is written in the letters `x1` to `x(k+m)` alone:

| Command | Answer |
|---|---|
| `valid ({x2}:sbf, {x1}:sbf):gh({x1 & x2'}:sbf) = {x2 & x1'}:sbf` | `T` |
| `valid {x1' & x2}:lh<sbf[1],sbf[1]>({x1'}:sbf) = {x1}:sbf` | `T` |

### Examples

| Command | Answer |
|---|---|
| `sat ex h:hemi<bv[4],bv[4]> (h({#b0011}:bv[4]) = {#b0110}:bv[4] && h({#b0101}:bv[4]) = {#b1100}:bv[4])` | `T` |
| `sat ex h:hemi<bv[4],sbf> h({#b0001}:bv[4]) & h({#b0010}:bv[4]) != 0` | `T` |
| `sat ex h:hom<bv[4],sbf> h({#b0001}:bv[4]) & h({#b0010}:bv[4]) != 0` | `F` |
| `sat ex h:hom<bv[1],bv[1]> ex x h(x) = x'` | `F` |
| `sat ex h:hom<sbf,sbf> ex x h(x) = x'` | `T` |
| `valid all h:hemi<sbf,sbf> all x all y (x <= y -> h(x) <= h(y))` | `T` |
| `sat always (ex h:hemi<sbf,sbf> (h(i1[t]:sbf) = o1[t]:sbf && o1[t] != i1[t]))` | `F` |
| `sat ex r:hemi<sbf,sbf> ((all x:sbf x <= r(x)) && r({p}:sbf) = {q}:sbf)` | `F` |

A hemimorphism can give disjoint arguments images with a nonzero meet.
A homomorphism preserves disjointness. In the seventh line Tau chooses
the operator anew at each step.

### What is not supported

These are refused with a message:

* an operator from an infinite algebra (`sbf`, `tau`, `qint`, functions over them)
with a condition on all arguments, as in `ex h:hemi<sbf,sbf> all x h(h(x)) = x'`: a
variable in its argument is bound by `all` within the scope of `ex h`, or by `ex`
within that of `all h`. Such formulas are undecidable in general.
A `hom` into a finite algebra is accepted with any condition:
`sat ex h:hom<sbf,bv[1]> all x (h(x) = 0 -> x = 0)` is `F`.
Accepted of the others are those where some operators only have to be
small, or only to be large, as in `all x h(x) <= a`, and two conditions on the hemimorphisms of a
quantifier, `all x x <= r(x)` and `all x g(x) <= h(x)`,
* a constant operator from an infinite algebra applied to a bound variable,
or to a stream argument outside the following cases. Tau can use a guard
limiting the argument to finitely many fixed values at the same step.
For a `hemi`, Tau can also use a bound in one direction when it can choose
the operator for the whole question. A quotation by itself cannot make
that choice. Fixed arguments must have a value, so take care with division,
remainder and casts. Operators from `bv[n]` have a finite table of images,
* a bound operator over time when Tau cannot establish a single choice for the
whole trace. In `ex h always ...` each trace may have its own h. A guard such
as `[t = 0]` can leave only one relevant step. For some repeated observations,
Tau can also keep a nonzero part of the domain on which every answer so far
agrees. Tau tries this extra game only when the operator quantifier is
outermost in the whole question, as in `ex h always ...` or its dual
`!(all h sometimes ...)`. In `always ex h ...` the choice can change at every step,
* constants of type `gh` and `lh`,
* a `gh` or an `lh` to functions over another algebra, as in
`gh<bf<sbf>[1->1],sbf[1]>`: both keep the elements that the functions are over, and
`{p}` is none of `sbf[1]`,
* streams of operators and operators passed as parameters to definitions,
* a join or meet under an operator when the argument need not attain the
bound, or the operator need not preserve it. For a `hom` or `hemi`,
`fex x h(x)` is `h(1)` and `fall x h(x)` is 0. Both endpoints are
available also for `h(f(0))` as f ranges over Boolean functions. An
`xhemi` preserves zero, so the meet is still zero, but its join may
exceed `h(1)`,
* an operator in a term that stands alone, as in `n hemi({p}:sbf -> {q}:sbf)({a}:sbf)`:
ask a formula, as in `solve hemi({p}:sbf -> {q}:sbf)({a}:sbf) = x`,
* a written `hemi` between different algebras in a term definition
or in an argument passed across steps. Write it where it is applied
or define a formula, as in
`J(x:bv[2], y:sbf) := (y = hemi({#b01}:bv[2] -> {a}:sbf)(x))`.

The extra game for one operator per trace gives a sufficient condition.
If it alone settles a question, Tau can still refuse its negation or a
larger formula containing it, including a conjunction or disjunction.

### How it is decided

An operator is always replaced by a condition on elements, so nothing is
approximated:

* an operator from `bv[n]` is given by its n values at the elements with one bit,
* otherwise the values at the arguments that occur are named, and one condition says
that some operator has these values: what is true of the arguments in the operations
that the kind keeps is true of the values. For a `hemi` and the arguments `a`, `b` with
the values `u`, `v`: `a = 0 -> u = 0`, `b = 0 -> v = 0`, `a <= b -> u <= v`,
`b <= a -> v <= u`,
* a closed formula over infinite algebras is decided without writing this
condition out, by the sets of points that a model can have,
* `gh` and `lh` are functions, and are treated as in the last section.

What takes time is the number of different arguments of one operator.

## **Bitvectors**

Another key ingredient of the Tau Language is bitvectors built from
usual Boolean algebra operations and variables, streams and bitvector constants.
They add the following to the above grammar for terms:

```
term => (term _ '+' _ term) | (term _ '-' _ term) | (term _ '*' _ term)
      | (term _ '/' _ term) | (term _ '%' _ term) | (term _ "!&" _ term)
      | (term _ "!|" _ term) | (term _ "!^" _ term) | (term _ "<<" _ term)
      | (term _ ">>" _ term) | ("(" "bv" [ "[" bit_width "]" ] ")" _ term)
      | ("(" "int" [ "[" bit_width "]" ] ")" _ term)
      | ("(" float_type ")" _ term)     -- float[e,p] or f16, f32, f64, f128
      | ("min" _ "(" _ term _ "," _ term _ ")")
      | ("max" _ "(" _ term _ "," _ term _ ")")
      | ("abs" _ "(" _ term _ ")")
      | ('-' _ term)
```

where `term` is as above. Three families of types have bit vectors as values:
`bv[n]` reads its `n` bits as a number from 0 to `2^n - 1`, `int[n]` reads
the same bits in two's complement, as a number from `-2^(n-1)` to
`2^(n-1) - 1` (see [Signed integers](#signed-integers)), and `float[e,p]` reads
`e + p` bits as a floating-point number (see
[Floating point](#floating-point)). The Boolean operators
act on the bits and are the same in all. The table gives the new operators for
`bv[n]`:

| Symbol            | Meaning                                                |
|-------------------|--------------------------------------------------------|
| `*`               | modular multiplication of bitvectors                   |
| `/`               | modular division of bitvectors                         |
| `%`               | modular remainder of bitvectors                        |
| `+`               | modular addition of bitvectors                         |
| `-`               | modular subtraction of bitvectors                      |
| `!&`              | bitwise nand of bitvectors                             |
| `!\|`             | bitwise nor of bitvectors                              |
| `!^`              | bitwise xnor of bitvectors                             |
| `<<`              | left shift of bitvector by a number of bits            |
| `>>`              | right shift of bitvector by a number of bits           |
| `(bv[n])`         | cast of a term to a bitvector of width `n`             |
| `(bv)`            | cast of a term to the width its atom gives             |
| `min(x, y)`       | unsigned minimum of two bitvectors                     |
| `max(x, y)`       | unsigned maximum of two bitvectors                     |
| `-x`              | the opposite, `0 - x`                                  |
| `abs(x)`          | the magnitude of a signed or floating-point value; refused on `bv[n]` |
| `(int[n])`        | cast of a term to a signed integer of width `n`        |

### Quantifiers over bitvectors

A quantified bitvector variable is eliminated symbolically, at any width,
when the conditions on it do not compete for its bits. In

```
qelim ex x:bv[32] ((x & c) = 0 && (x & a) != 0 && (x & b) != 0).
%1: b:bv[32] c' != 0 && a:bv[32] c' != 0
```

both inequations are helped by a larger `x`, and the equation allows every
`x` up to `c'`. That largest value serves them both, so the answer needs no
quantifier. The same holds for any number of
inequations that want one value of each bit, for a single inequation beside
any number of equations, and for inequations over different variables that no
other condition links; for `all`, read equations for inequations and the other
way round.

In `ex x:bv[8] ((x & a) != 0 && (x' & b) != 0)` the two inequations do
compete: `x` must hold a bit of `a` and leave out a bit of `b`. When `a` and
`b` are the same single bit no `x` does both, so the answer is not just
`a != 0 && b != 0`, as it would be over `sbf`, where every nonzero value can be
split. The two also need two bits together, and `qelim` says so with a
subtraction: `u & (u - {1}:bv[8])` is `u` without its lowest bit, so it is
nonzero exactly when `u` has at least two bits.

```
qelim ex x:bv[8] ((x & a) != 0 && (x' & b) != 0).
%1: b:bv[8] != 0 && (a|b)&(a|b-{ 1 }:bv[8]) != 0 && a:bv[8] != 0
```

(`-` binds looser than `|`, so `a|b-{ 1 }` is `(a|b) - { 1 }`.) `n` and the
commands that decide a formula do not write such subtractions.

`qelim` leaves no quantifier over a `bv[n]` or an `int[n]`. For comparisons it
tries only the values at which one of them can begin to hold, and an equation
such as `ex x:bv[32] x * y:bv[32] = z:bv[32]` holds exactly when no bit of `z`
lies below the lowest bit of `y`. Where no such rule applies, it writes out the
formula for every value of the variable. The answer can then be very long at
large widths, and a time or memory limit is what ends the command early.

### `0` and `1` in bitvectors

As in every Boolean algebra, `0` and `1` denote the bottom and the top
element. For `bv[n]` the bottom is the all-zeros vector and the top is the
**all-ones** vector `2^n - 1`, so `1:bv[8]` is `255`. The number one is a
constant, `{1}:bv[8]`. Here are examples for `bv[8]`.

| written                    | meaning for `bv[8]`                                   |
|----------------------------|-------------------------------------------------------|
| `1:bv[8]`, `x + 1`         | `255` and `x + 255`, i.e. `x - {1}` modulo 256         |
| `{1}:bv[8]`, `x + {1}:bv[8]` | the number one; the successor of `x`                |
| `x <= 1`                   | always true                                           |
| `1 <= x`                   | `x = 255`, i.e. `x' = 0`                              |
| `x'`                       | `255 - x`, the bitwise complement                     |
| `(bv[8]) 1:bv[4]`          | `{15}:bv[8]`: the cast widens `1111` with zeros       |
| `n {255}:bv[8]`            | prints `1:bv[8]`: all ones is shown as the top        |

A value given to an input stream is a number instead: every bare decimal
given to a bitvector input is the number it names, so `1` given to a `bv[8]`
input is the number one, the same value as `{1}` (or `{1}:bv[8]`, `#x01`), and
all ones is `255`. Any number may be given bare (`5`, `#b101`, `16777215` to a
`bv[24]` input). The output of a run writes each value so that an input reads
it back as itself: all ones is `255`, and the number one is `{ 1 }`, which is
the number one in a formula too, where a bare `1` is all ones (at `bv[1]`,
where the number one and all ones are one value, it is `1`). In a `solve`
solution all ones is `{ 255 }:bv[8]`. For example:

```
tau> run 3 steps G(o1[t]:bv[8] = i1[t]:bv[8])
i1[0] : bv[8] := 1
o1[0] := { 1 }
i1[1] : bv[8] := { 1 }
o1[1] := { 1 }
i1[2] : bv[8] := 255
o1[2] := 255
```

An input takes `{ 300 }` and `{ #x12c }`, each with
or without its type, `{ 300 }:bv[24]`, and the bare `300`, `#x12c` and `#b101`
besides. A formula takes a bare `300` too, but bits in braces only, `{ #x12c }`. An
input with a type needs the braces, so `300:bv[24]` is refused there. A value too
wide for its stream is refused, never cut.

A bare `1` in the formula is still all ones: `G((i1[t]:bv[8] = 1) ?
(o1[t]:bv[8] = {1}:bv[8]) : (o1[t]:bv[8] = {0}:bv[8]))` writes `{ 1 }` for the
input `255` and `0` for the input `1`.

Tau warns about a bare `1` at `bv[n]`, `n > 1`, that stands where a number is
likely meant: beside `+ - * / % << >> & | ^`, `min` or `max`, in an order, in a
call, and in an equation with a term that is no Boolean combination, as in
`x:bv[3] = 1` or `x >> 1`, a shift by 7. In `x | x' = 1` the top is meant and
nothing is said. `0'` and `1:bv[3]` write all ones without the warning.

Decimal integers from 2 on need no braces. `x + 5`, `255:bv[8]` and `10` are
`x + {5}`, `{255}:bv[8]` and `{10}`. `x + 2` adds two and
`x + 1` adds `2^n - 1`, so write `x + {1}`, and read a bare `1` in a printed
formula as "all ones". A number takes its type from what stands beside it, or as the
argument of a call from the parameter, `f(2)` with `f(x:bv[8]) := x < 5`, as a constant
in braces does, and is refused where nothing gives one: `n x = 5` asks for
`5:bv[8]` or `x:bv[8]`. A product with a number needs its sign: `x y` is `x & y`, but
`x 5` and `5x` are syntax errors, write `x & 5`, and `x5` is a variable. The
saturating idioms below rely on the top: `i1'` is `2^w - 1 - i1` because the
complement is taken against all ones.

`min` and `max` are call-style builtins, defined for `bv[n]`, `int[n]` and
`float[e,p]` only: using them on operands of any other type is a type-resolution
error. They compare as the comparison operators of the type do, unsigned on `bv[n]`:
`max({200}:bv[8], {100}:bv[8])` is `{200}:bv[8]`, although its bits are the
negative number -56 in `int[8]`. See [Reserved symbols](#reserved-symbols)
for calls that share a name with a definition.

The `(bv[n])` entry is a cast. It converts its operand to the bitvector type
of the given width, for example:

```
(bv[8]) x:bv[4] = { #x0f } : bv[8]
```

Written without a width, the cast takes the width of the other side of its
atom, else the width of its operand: `(bv) x:bv[4] = y:bv[8]` is
`(bv[8]) x:bv[4] = y`, and `(bv) x:bv[4] = 0` is `x = 0`.

The cast operand must be a parenthesized term, a constant, a variable, a
function call, a `min` or `max` call, `0`, `1`, a negation, a term with a `-` before
it, a functional quantifier or another cast; wrap anything else in parentheses. An operand is
typed on its own, `(bv[8]) (x:bv[4] & z)` by the type of `x`: a bare `0` with nothing else to type it takes the width of
the cast (`(bv[8]) 0` is `0:bv[8]`), while a bare `1`, the top of its width,
must give one (`(bv[8]) 1:bv[4]` is `{ 15 }:bv[8]`).

A cast converts among the types `bv[n]`, `int[n]` and `float[e,p]` only (what it does
with a sign and with a floating-point number is told in
[Signed integers](#signed-integers) and [Floating point](#floating-point)). Its
operand must be a term of one of them, and its result takes
part in the surrounding formula like any other term of its type: casting an `sbf` or
`tau` term, or mixing a cast with a non-bitvector sibling as in
`((bv[8]) x:bv[4]) & y:sbf = 0`, is a type error reported during type
inference.

### Signed integers

`int[n]`, for `n` from 1 to 65535, is the type of signed integers of `n` bits
in two's complement. Its values are the bit vectors of `bv[n]`, read otherwise:
the bits `1001` are 9 in `bv[4]` and -7 in `int[4]`.

**Constants.** A decimal is the number, with a minus sign when it is negative,
and must be in the range of the type, `{-8}:int[4]` to `{7}:int[4]`. From 2 on it
needs no braces, as in `x:int[4] < 7`, and a negative one from `-2` down needs none either,
but for the least number of the type, `{-8}:int[4]`. Binary
and hexadecimal digits are the bits: `{#b1111}:int[4]` is -1. `0` is the
number 0. A bare `1` would be the top of the algebra, all ones, which is the
number -1 here, so it is refused: write `{1}` for the number one and `{-1}`,
or `0'`, for all ones. A result prints all ones as `{ -1 }`. Streams of type
`int[n]` read and write signed decimals, and there `1` is the number one.

**What the sign changes.** `&`, `|`, `'`, `^`, `=`, `+`, `-`, `*` and `<<` give the same
bits as in `bv[n]`. These differ:

| operator                                | in `int[n]`                                                |
|-----------------------------------------|------------------------------------------------------------|
| `<`, `<=`, `>`, `>=`, intervals, `min`, `max` | the order of the signed numbers                      |
| `/`, `%`                                | rounded toward zero; the remainder has the sign of the dividend |
| `>>`                                    | copies the top bit in: `x >> k` is `x / 2^k` rounded down  |
| a cast of an `int[m]` to a wider type   | copies the top bit into the new bits                       |
| `-x`, `abs(x)`                          | the opposite, and the magnitude; `abs` is refused on `bv[n]` |

```
sat {-7}:int[4] < {3}:int[4]                             T
sat {9}:bv[4] < {3}:bv[4]                                F    (the same bits, unsigned)
sat min({-1}:int[8], {1}:int[8]) = {-1}:int[8]           T
sat {-3}:int[4] / {2}:int[4] = {-1}:int[4]               T    (toward zero)
sat {-3}:int[4] % {2}:int[4] = {-1}:int[4]               T
sat {-3}:int[4] >> {1} = {-2}:int[4]                     T    (down)
sat {127}:int[8] + {1}:int[8] = {-128}:int[8]            T    (wraps, under `overflow on`)
sat {-128}:int[8] / {-1}:int[8] = {-128}:int[8]          T    (wraps as well)
valid all x:int[8] ex y:int[8] (y > x)                   F    (x = 127)
realizable always (o1[t]:int[8] > i1[t]:int[8])          F    (the input 127)
realizable always (o1[t]:int[8] >= i1[t]:int[8])         T
```

In a complement and in the Boolean order the bits count, not the number: the
bottom `0` and the top, all ones, are 0 and -1, neither the least nor the
greatest number. `x & y' = 0` is the Boolean order of `int[n]`, `x <= y` the
order of the numbers.

**Casts.** A cast gives the value of the target congruent to the number modulo
`2^d`, `d` the width of the target: bits are dropped, or the source is extended
by its own type, a `bv` with zeros and an `int` with copies of its top bit.
Between `bv[n]` and `int[n]` it keeps the bits.

```
sat (int[4]) {9}:bv[4] = {-7}:int[4]                     T
sat (int[8]) {-7}:int[4] = {-7}:int[8]                   T
sat (bv[8]) {-1}:int[4] = {255}:bv[8]                    T    (extended as a signed value)
sat (int[3]) {7}:int[5] = {-1}:int[3]                    T    (three bits kept)
```

**Signed beside unsigned.** An `int` and a `bv` meet only through a cast, for
they can be equal as bits and different as numbers: `{-1}:int[4] < {15}:bv[4]`
is a type error, and `(int[5])` on both sides compares the numbers. Under
`overflow off` arithmetic mixes them, see [below](#typed-widths-overflow-off).
The amount of a shift is a written number or a `bv`, never an `int`:
`x:int[8] >> y:bv[8]` is fine, `x:int[8] >> y:int[8]` is refused. The
amount of a shift of an `int` may have another width than the value (that of a
`bv[n]` is a `bv[n]` too, a cast changes its width), and counts as the number it
is: by the width of `x` or more, `x << y` is 0 and `x >> y` is 0 or -1. A
written amount has no type, so `x:int[4] >> {16}` shifts by 16, which is no
number of `int[4]`; `{-1}` and `{2}:int[4]` are refused as amounts, and so is a
floating-point value.

`solve --min` and `solve --max` give the least and the greatest signed number.
A specification over `int[n]` streams is decided and run as one over `bv[n]`
streams of the same width. An uninterpreted constant `<:c>` of type `int[n]`
that a run must choose takes the first of 0, 1, 2, ..., and then -1, -2, ...,
that its condition allows.

### Floating point

`float[e,p]` is the type of the binary floating-point numbers of IEEE 754 with
`e` exponent bits and a precision of `p` bits, the leading bit counted, so its
values are the patterns of `e + p` bits. `e` is from 3 to 15 and `p` from 2 to
113, at most `2^(e-1) - 1`; another format is refused where it is written. The
usual formats have short names:

| name   | type           | name   | type            |
|--------|----------------|--------|-----------------|
| `f16`  | `float[5,11]`  | `f64`  | `float[11,53]`  |
| `f32`  | `float[8,24]`  | `f128` | `float[15,113]` |

**Constants.** `{1.5}:f32`, `{-0.0}:f32`, `{1e-3}:f32` and `{3}:f32` are the
values nearest to the number, ties to the even last digit, whatever the rounding
in force (below). `{inf}`, `{-inf}` and `{nan}` are the infinities and the NaN
("not a number") that the operations give. `{0x1.8p1}:f32` is a number in C's
hexadecimal notation, here 3.0, and is refused when the type does not hold it
exactly. `{#x3fc00000}:f32` gives the bits, here those of 1.5: every pattern can
be written so. A decimal without sign and exponent needs no braces, `1.5:f32` or
`x + 0.25`. A decimal that rounds past the largest
value is refused: write `{inf}`; one that rounds to it is that value, as `{3.4028235e38}:f32`, which Tau prints for it. `0`
is `+0.0`. A bare `1` would be all ones, a NaN, and is refused: write `{1.0}`. A
value prints as the shortest decimal that reads back as itself, and a NaN other
than `{nan}` as its bits.

**Equality is that of the bits**, as in every Boolean algebra: `{0.0} = {-0.0}`
is false, and a NaN equals itself. The Boolean operators act on the bits.

**The order** `<`, `<=`, `>`, `>=`, with `min`, `max` and intervals, is the
total order of IEEE 754: the NaNs with the sign bit, `-inf`, the negative
numbers, `-0.0`, `0.0`, the positive numbers, `inf`, the other NaNs. On numbers it
is their order, and `x >= y` is `!(x < y)` for every two values. The comparisons
of C, false when a side is a NaN and with the two zeros equal, have names of their
own.

| operation                                        | meaning                                            |
|--------------------------------------------------|----------------------------------------------------|
| `x + y`, `x - y`, `x * y`, `x / y`               | the exact result, rounded once                     |
| `sqrt(x)`, `fma(x, y, z)`                        | the square root; `x * y + z` rounded once          |
| `rem(x, y)`                                      | `x - y * n`, `n` the integer nearest to `x / y`; exact |
| `rint(x)`                                        | the nearest integer, by the rounding in force      |
| `floor(x)`, `ceil(x)`, `trunc(x)`, `round(x)`    | the integer below, above, toward zero, nearest with ties away from zero |
| `-x`, `abs(x)`, `copysign(x, y)`                 | the sign bit flipped, cleared, taken from `y`      |
| `feq(x, y)`, `flt`, `fle`, `fgt`, `fge`          | C's `==`, `<`, `<=`, `>`, `>=`: formulas           |
| `isnan(x)`, `isinf`, `isfinite`, `iszero`, `isnormal`, `issubnormal`, `signbit` | the class of `x`: formulas |
| `bits(x)`, `frombits(b)`, `frombits(b):f32`      | the bits of `x` as a `bv[e+p]`, and the value of given bits |

A function you define with one of these names and as many operands wins over
the operation (see [Reserved symbols](#reserved-symbols)). An operation whose result
is no number gives the one NaN `{nan}`, on every machine; there are no flags and
no traps. `x / 0` is an infinity or `{nan}`, never an error. There is no `%`
(write `rem`) and no shift.

**Rounding.** A result that the type does not hold is rounded. The directive
`rounding even | away | up | down | zero` says how, for what follows it, as
`overflow` does: to nearest with ties to the even last digit (the default), to
nearest with ties away from zero, toward `+inf`, toward `-inf`, toward zero. It
can precede a definition or the first statement, including inside a `{ }:tau`
constant. `reset` restores the default. An operation keeps the rounding it
was written under, also in a definition used elsewhere.

**Casts convert the number.** `(f32) x` is the number `x`, an integer or a value
of another format, rounded in the mode in force; `(int[8]) x` and `(bv[8]) x` of
a floating-point `x` drop its fraction. Where the type does not hold the number
(a NaN, an infinity, 300 in an `int[8]`), the cast has no value under
`overflow off` and the atom around it is false; under `overflow on` it is the
nearest number of the type, and 0 for a NaN. `bits` and `frombits` keep the bits
instead. A floating-point value meets an integer or another format only through a
cast, and `overflow off` changes no type of floating-point arithmetic: `x + y`
has the type of `x` and `y`.

```
sat {0.1}:f32 + {0.2} = {0.3}                                 T
sat {0.1}:f64 + {0.2} = {0.3}                                 F
sat {16777216.0}:f32 + {1.0} = {16777216.0}                   T    (2^24 + 1 has 25 bits)
rounding up. sat {16777216.0}:f32 + {1.0} = {16777218.0}      T
sat {1.0}:f32 / {0.0} = {inf}                                 T
sat {0.0}:f32 / {0.0} = {nan}                                 T
sat {-0.0}:f32 < {0.0}                                        T
sat flt({-0.0}:f32, {0.0})                                    F
sat feq({nan}:f32, {nan})                                     F
sat bits({1.0}:f32) = {#x3f800000}:bv[32]                     T
sat (f32) {16777217}:int[32] = {16777216.0}                   T
sat (int[8]) {-2.7}:f32 = {-2}:int[8]                         T
valid all x:float[4,4] all y:float[4,4] (x + y = y + x)       T
valid all x:float[4,4] (x + {0.0} = x)                        F    (x = -0.0, or another NaN)
valid all x:float[4,4] (isfinite(x) -> ex y fgt(y, x))        T
```

The operations are computed by one implementation, the same for constants, for a
run and for the questions given to the solver, and never by the floating point of
the machine.

### Division and remainder by zero

Under `overflow on`, the default, division and remainder are total functions
with the SMT-LIB semantics of `bvudiv` and `bvurem` (as implemented by CVC5).
Neither raises an error on a zero divisor; instead, for a bitvector `x` of
width `w`:

```
x / 0  =  2^w - 1     (all-ones, the maximum value of bv[w])
x % 0  =  x
```

In `int[n]` they are the signed `bvsdiv` and `bvsrem`: `x / 0` is -1 for a
dividend from 0 up and 1 for a negative one, and `x % 0` is `x`.

In particular `x / 0` in `bv[w]` yields the *maximum* of the type — the least safe
default for anything metering, pricing or otherwise accumulating — so never
rely on it implicitly. The same rule reaches `x / x` and `0 / x`: both are
`{1}` and `0` only for `x != 0`, and the maximum at `x = 0`, so the
normalizer leaves them unfolded while `x` is symbolic; `1 / 0` and `1 % 0`
are the all-ones top element again. When a divisor can be zero, guard it in the
specification and pick the zero-case value explicitly:

```
always ( ( i2[t]:bv[24] != { #x000000 }:bv[24] && o1[t]:bv[24] = ( i1[t]:bv[24] / i2[t]:bv[24] ) )
      || ( i2[t]:bv[24] =  { #x000000 }:bv[24] && o1[t]:bv[24] = { #x000000 }:bv[24] ) ).
```

Here `1200 / 3` gives `400` as usual, while a zero divisor gives `0` — the
spec author's own choice — instead of the inherited `16777215`.

Under `overflow off`, Tau refuses a question if the answer depends on
the value of a quotient or remainder at zero. See
[Typed widths: `overflow off`](#typed-widths-overflow-off).

### Overflow warnings

Under `overflow on`, Tau warns about reachable operations with no exact
result. After `realizable` or `unrealizable` in the
REPL, and after `realizable` and `unrealizable` of the C++ API called with a text,
Tau warns once per operation of the specification that a run reaches
without an exact value (the Python bindings give no overflow warning):

* a division or a remainder whose divisor is 0;
* under `overflow on`, the least number of an `int[n]` divided by -1, whose
  quotient `2^(n-1)` the type does not hold: it wraps to the least number;
* with `bv-widening` on, a subtraction that goes below 0 and a shift by a
  variable amount that pushes bits out (see "Exact (widened) arithmetic
  mode" below).

Only operations the check can state outside every binder are examined: an
atom that reads a variable bound by a quantifier of the specification gives
no warning. The check skips subtraction of two constants and shifts by a
constant amount. A nonzero constant divisor rules out division by zero,
but a signed quotient can still wrap. The same operation written twice in
one atom is warned once.

A run reaches the operation when some trace of the specification has a step
where that case holds and the atom the operation stands in is true there,
so the atom reads the fallback value. An operation guarded by a conjunction
is silent: the example above gives no warning. A guard written as an
implication is not: `always (i2[t]:bv[24] != { #x000000 }:bv[24] ->
o1[t]:bv[24] = i1[t]:bv[24] / i2[t]:bv[24])` leaves the atom free where the
divisor is 0, a trace makes it true there, and the warning says that a
controller can avoid it. Without a guard, `always o1[t]:bv[24] =
i1[t]:bv[24] / i2[t]:bv[24]` gives

```
overflow: the divisor is 0, where the quotient is the maximum of its type, and a run of the specification reaches it (for example ...); the inputs can force it on every controller (value=i1[t]:bv[24] / i2[t]:bv[24])
```

The example writes each value as a `solve` solution does: all ones is
`{ 255 }:bv[8]`, never a bare `1`. For a realizable specification the
warning says whether a controller can avoid the case or the inputs can force
it. Without an input, it says whether every run reaches the case. Each
case costs a satisfiability question. A reachable case can also need a
`solve` for the example and, after a realizable verdict, a realizability
question. Consecutive operations with the same condition in the same atom
share these answers. A question that passes `bv-solve-timeout`, or that
fails, leaves the verdict as it is. Its warning names the limit or error
that stopped the check.

```
overflow: the divisor is 0, where the quotient is the maximum of its type, and whether a run of the specification reaches it could not be decided: bitvector time limit reached (bv-solve-timeout, 1 s) (value=...)
```

Tau checks every eligible operation under the command's time and memory
limits. `set overflow-warnings off` (`--overflow-warnings false`) turns the
warnings off.

### Overflow: checked and saturating arithmetic

`+`, `-`, `*` and `<<` are modular, with the SMT-LIB semantics of `bvadd`,
`bvsub`, `bvmul` and `bvshl`: results wrap around at the bit width silently —
there is no error, no flag and no carry bit. A wrapped value looks like any
other value, so a specification that must not wrap has to say so itself. Since
Tau is a constraint language, the overflow condition is expressible with the
ordinary operators, and a specification can branch on it. The patterns below
are the recommended forms; all examples use `bv[24]`, whose maximum is
`{ #xffffff }` (16777215), but nothing in them is width-specific.

**Saturating addition.** Unsigned addition overflowed iff the sum is smaller
than an operand:

```
always ( ( ( i1[t]:bv[24] + i2[t]:bv[24] ) >= i1[t]:bv[24] && o1[t]:bv[24] = ( i1[t]:bv[24] + i2[t]:bv[24] ) )
      || ( ( i1[t]:bv[24] + i2[t]:bv[24] ) <  i1[t]:bv[24] && o1[t]:bv[24] = { #xffffff }:bv[24] ) ).

  16777115 + 100  ->  16777215   (exact sum, no clamp needed)
  16777215 + 100  ->  16777215   (clamped instead of wrapping to 99)
```

**Checked multiplication by a constant.** The largest safe operand
`floor((2^w - 1) / n)` is itself a constant, so the guard is a plain
comparison — no arithmetic at all. For `n = 5` at width 24 the threshold is
`{ #x333333 }`:

```
always ( ( i1[t]:bv[24] <= { #x333333 }:bv[24] && o1[t]:bv[24] = ( i1[t]:bv[24] * { #x000005 }:bv[24] ) )
      || ( i1[t]:bv[24] >  { #x333333 }:bv[24] && o1[t]:bv[24] = { #xffffff }:bv[24] ) ).

  3355443  ->  16777215   (largest exact product)
  3355444  ->  16777215   (clamped instead of wrapping to 4)
```

**Checked multiplication by a variable.** When the multiplier is itself a
stream there is no precomputable threshold; the round-trip test
`(a * b) / b = a` detects the wrap (guard the divisor per
[Division and remainder by zero](#division-and-remainder-by-zero)):

```
always ( ( i2[t]:bv[24] != { #x000000 }:bv[24] && ( ( i1[t]:bv[24] * i2[t]:bv[24] ) / i2[t]:bv[24] ) =  i1[t]:bv[24]
           && o1[t]:bv[24] = ( i1[t]:bv[24] * i2[t]:bv[24] ) )
      || ( i2[t]:bv[24] != { #x000000 }:bv[24] && ( ( i1[t]:bv[24] * i2[t]:bv[24] ) / i2[t]:bv[24] ) != i1[t]:bv[24]
           && o1[t]:bv[24] = { #xffffff }:bv[24] )
      || ( i2[t]:bv[24] =  { #x000000 }:bv[24] && o1[t]:bv[24] = { #x000000 }:bv[24] ) ).

  4000000 * 5  ->  16777215   (detected; the raw product wraps)
```

**Saturating (monus) subtraction.** Underflow is an ordering comparison:

```
always ( ( i1[t]:bv[24] >= i2[t]:bv[24] && o1[t]:bv[24] = ( i1[t]:bv[24] - i2[t]:bv[24] ) )
      || ( i1[t]:bv[24] <  i2[t]:bv[24] && o1[t]:bv[24] = { #x000000 }:bv[24] ) ).

  100 - 1000  ->  0   (clamped instead of 16776316)
```

Getting the addition predicate subtly wrong is easy, so prefer copying these
forms over re-deriving them.

With the [`min`/`max` builtins](#bitvectors), the two saturating forms above
collapse to single expressions — no branch at all. `i1'` is the bitwise
complement, i.e. `2^w - 1 - i1`, so the addend below can never push the sum
past the maximum:

```
always o1[t]:bv[24] = ( i1[t]:bv[24] + min(i2[t]:bv[24], i1[t]:bv[24]') ).   # saturating +
always o1[t]:bv[24] = ( i1[t]:bv[24] - min(i1[t]:bv[24], i2[t]:bv[24]) ).    # saturating (monus) -
```

The checked-multiplication patterns keep their branches: the product itself
wraps, so no post-hoc `min` can recover it. The
[exact (widened) arithmetic mode](#exact-widened-arithmetic-mode) below lifts
exactly this restriction, for callers willing to opt in.

**Signed saturation.** The sum of two signed values can leave the range at
both ends. In a type one bit wider it is exact, and `min` and `max` bring it
back into the range before the cast:

```
always o1[t]:int[8] = (int[8]) max(min((int[9]) i1[t]:int[8] + (int[9]) i2[t]:int[8], {127}:int[9]), {-128}:int[9]).

   100 +  100  ->   127
  -100 + -100  ->  -128
```

### Typed widths: `overflow off`

The directive `overflow off` makes the width of a bitvector term part of
its type. `overflow on` is the wrap-around arithmetic described above
(`{1} + {3} = 0` in `bv[2]`). `overflow on` is the default. The directive is
part of the program, not an option of the tool:

* in the REPL and in `-e`, it holds from where it stands until the next
  `overflow` directive, on the same line too; `reset` restores the default;
* in a specification file, it is a part of its own (`overflow off.`) and
  holds for the parts after it. Definitions may stand under different modes,
  the statements may not: a directive after the first statement is refused;
* in a tau constant, it can precede a definition or the first statement:
  `{ overflow off. all x:bv[8] ((bv[9]) x <= x + x) }:tau`. A constant
  without one is read in the mode where the constant stands. A constant typed
  in another mode than the one in force is shown with its directive.

A definition made under `overflow off` keeps its exact arithmetic when called under
`overflow on`, and the other way round. In the REPL, `overflow off` is
refused while `bv-widening` is on, and `set bv-widening on` under
`overflow off` is undone with an error. A tree typed under `overflow off`
keeps its exact widths when `bv-widening` is on: the widening pass does not
change it.

**The rule.** Under `overflow off` the width `W` of a term follows from its
syntax:

| Term                                    | Width                                                   |
|-----------------------------------------|---------------------------------------------------------|
| a variable, stream or constant of type `bv[n]` or `int[n]` | `n`                                  |
| an untyped constant                     | the width its position gives; an error when none does   |
| the untyped literal `0` where nothing gives a width | 0: it is the zero of whatever it meets      |
| `a + b`                                 | `max(W(a), W(b)) + 1` if both widths are positive, otherwise the larger width |
| `a * b`                                 | `W(a) + W(b)`                                           |
| `a << k`, `k` a written constant        | `W(a) + k`                                              |
| `a >> k`, `k` a written constant        | `W(a)`                                                  |
| `a / b`                                 | `W(a)`                                                  |
| `a % b`                                 | `W(b)`                                                  |
| `min(a, b)`, `max(a, b)`                | `max(W(a), W(b))`                                       |
| `a'`, `a & b`, `a \| b`, `a ^ b`, `!&`, `!\|`, `!^` | the operands' width, which must be one; a sum or a product counts at its own width: `(x:bv[8] + y:bv[8]) & {15}:bv[9]` has 9 bits, and `(x:bv[8] + y:bv[8]) & z:bv[8]` is refused |
| `(bv[n]) a`                             | `n`: narrowing drops the high bits, widening extends `a` by its own type (an `int` by copies of its top bit) |
| `(bv) a`                                | `W(a)`, also beside a side of another width: `(bv) y:bv[8] = x:bv[4]` is refused (write the width, `(bv[4]) y:bv[8] = x:bv[4]`; under `overflow on` it narrows `y` to 4 bits) |
| `fall x t`, `fex x t`                   | `W(t)`, which must be the width of `x`                  |
| a call `f(a1, ...)`                     | the width of the result of `f`. Each argument must match its parameter. |

A right shift keeps the width of its word. When one or more successive
right shifts discard every bit of an unsigned word, their zero contributes
no bits to an enclosing arithmetic operation. The word is still read, so a
specification that starts at step 0 needs its step. An update asks only whether
its value matters ([Steps without a value](#steps-without-a-value)).
A signed right shift keeps the sign bit.

Each operator is computed at a width at which it cannot wrap, its operands
extended: `x:bv[8] + y:bv[8]` is a `bv[9]`, and `{200}:bv[8] +
{100}:bv[8]` is `{300}:bv[9]`. Bits are dropped only by a cast: a written
narrowing.

**Signed results.** A difference can be negative, so it is an `int` whatever
its operands are. In an arithmetic operator (`+`, `-`, `*`, `/`, `%`) with an
`int` operand the result is an `int`, and a `bv[m]` operand beside it counts as
the `int[m+1]` that holds the same numbers:

| Term                                    | Type                                                    |
|-----------------------------------------|---------------------------------------------------------|
| `a - b`, both `bv` or both `int`        | `int[max(W(a), W(b)) + 1]` if either width is positive, except that an `int` minus a widthless zero keeps its width. Two widthless zeros supply no width. |
| `a + b`, `a * b`, both `int`            | an `int` of the width in the table above                |
| `-a`; `abs(a)`, `a` an `int`            | `int[W(a) + 1]`                                         |
| `a / b`, both `int`                     | `int[W(a) + 1]`: the least number divided by -1 needs the bit |
| `a % b`, both `int`                     | `int[W(b)]`                                             |
| `a << k`, `a >> k`, `min(a, b)`, `max(a, b)`, `a` and `b` `int` | an `int` of the width in the table above |

```
overflow off. sat {5}:bv[8] - {7}:bv[8] = {-2}:int[9]            T
overflow off. sat {127}:int[8] + {1}:int[8] = {128}:int[9]       T
overflow off. sat {-128}:int[8] / {-1}:int[8] = {128}:int[9]     T
overflow off. sat {-8}:int[4] * {-4}:int[3] = {32}:int[7]        T
overflow off. sat {15}:bv[4] + {-1}:int[4] = {14}:int[6]         T
overflow off. valid all x:int[8] (x + {1}:int[8] > (int[9]) x)   T
```

An operation is as wide inside a difference as it is alone: `0 << {3}` has 3 bits
in `(0 << {3}) - {1}:bv[2]` too, which is an `int[4]`.

In `x:int[8] = -100` the minus supplies the sign, leaving seven bits for
the unsigned number 100. `x:int[8] = -{100}:int` is refused: there the
number itself must fit in seven **signed** bits, -64 to 63. Write `-100` or
`{-100}:int[8]`; for the least value write `{-128}:int[8]`.

`min`, `max`, the Boolean operators and the sides of a comparison need operands
of one family. Floating-point arithmetic keeps its type, so its operands and its
result have one: `{1.0}:f16 + {1.0}:f16` is an `f16`, and to compare it with an
`int`, or to add one, is a type error.

A result (`n`, `qelim`, `dnf`, a history entry) prints so that it reads back
under `overflow off` to the same widths: the casts the rule adds are left
out, `(bv[9]) z:bv[8] = x:bv[8]+y:bv[8]`, a constant operand prints at the
width that gives its operator its width when its value fits there,
`{ 3 }:bv[4]*x:bv[4] = (bv[8]) z:bv[4]`, and an operator that the result
computes at another width than its text gives prints under a cast to its
own width, `z = (bv[9]) (y:bv[8]+{ 300 }:bv[9])`. `n` of that text has
the same meaning, and over `bv[n]` the same text. So it is where only the answer
has arithmetic: some `x:bv[4]` lies between `a` and `b` where `a < b` and
`(bv[4]) (a+{ 1 }:bv[4]) < b`.

A Boolean function such as `f(x):bv[8] := x'` has one type for its
parameters and its result. Under `overflow off` an arithmetic expression
in a function body has the width in the table above. For example,
`f(a:bv[8]) := a + a` takes eight bits and returns nine.
`sat f({200}:bv[8]) = {400}:bv[9]` gives `T`. The product in
`g(a:bv[4]) := a * a` takes two four-bit operands and returns eight bits.
A type written on the head must agree with the result. To drop high bits
write a cast around the expression. A function keeps the mode in which
it was defined when called in another mode.

In `min` and `max` a bare number takes the type required at that
position. The result type, a parameter of a call or the other operand
of `&` can supply it. Otherwise the number takes the type of the
operand beside it. When two such operands share a position, the wider
one gives the width. Two bare numbers, as in `max({3}, {5})`, need
a type from the position.

| Definition under `overflow off` | Result type | What gives the width |
|---|---|---|
| `f(x:bv[8]) := min(x, {100})` | `bv[8]` | the parameter |
| `g(x:bv[8]) := max((bv[4]) x, {9})` | `bv[4]` | the cast |
| `f(x:bv[4], y:bv[7]) := max(x, {9}) & (y + y)` | `bv[8]` | the sum |
| `f(x:bv[4], y:bv[8]) := max(x, {9}) & min(y, {12})` | `bv[8]` | the wider parameter |

An indexed function must keep its type from step to step. In this version
it still refuses arithmetic other than `min` and `max` under `overflow off`,
and a division or a remainder in a function has to be written as a predicate
or in place.

These are type errors, each with what to write instead:

* a comparison or an interval whose sides differ in width:

  ```
  overflow off. sat x:bv[8] + y:bv[8] = z:bv[8]

  the sides of `x:bv[8]+y:bv[8] = z:bv[8]` have widths 9 and 8.
    Write `(bv[8]) (x:bv[8]+y:bv[8]) = z:bv[8]` to compare modulo 2^8, or `x:bv[8]+y:bv[8] = (bv[9]) z:bv[8]` to compare exactly.
  ```

* a Boolean operator over different widths, a call argument whose type is
  not its parameter's;
* a term whose width nothing determines: `x:bv[8] + {3}`, `0 + 0`, `x:bv[8] + 0 / 0`,
  `(0 !& 0) * x` (a complement of `0` is all ones of a width nobody gave);
* a comparison of an `int` with a `bv`, as of a difference with an unsigned
  value: `x:bv[8] - y:bv[8] = z:bv[8]` has the types `int[9]` and `bv[8]`;
  write `(bv[8]) (x - y) = z` to compare modulo `2^8`, or `x - y = (int[9]) z` to
  compare the numbers;
* a shift, `<<` or `>>`, by anything but one written number: `x << {2}` is
  fine, `x << y`, `x << f(y)` and `x << ({1} + {1})` are refused, also
  under a cast. Under `overflow on` a shift by a variable stays as it was;
* a width over the widest bitvector type, `bv[65535]`.

**Division and remainder by zero.** Under `overflow off`, the result of
`x / 0` or `x % 0` can be any number of its result type. Equal operands of
the same types give the same quotient at a step, and likewise the same
remainder. The two operations are independent. The choice can change at
the next step.

The tables give `0 / y` the width of the bare zero. A comparison such
as `x = 0 / y` can supply that width. Where no width is supplied, as in
`x + (0 / y)`, Tau reserves the width of `y` for the quotient and allows
for a carry in the sum. A divisor known to be nonzero, such as
`{1}:bv[3]` or `y | {1}:bv[3]`, leaves the quotient at zero bits.
Likewise, if the remainder `x % 0` has no width from its context,
it needs the width of `x`. If neither operand supplies a width either,
give the divisor a type.

A quotient at zero is compared within one choice of the quantified variables.
A text whose answer hangs on the same division at two values of a quantified
variable is refused, such as
`sat all x:bv[2] (x / {0}:bv[2] != 0 && x' / {0}:bv[2] = 0)`.

At a given step a fixed read and a moving read of one stream are one value,
so they have one quotient: at step 2, `o1[2]:bv[8] / {0}:bv[8]` and
`o1[t]:bv[8] / {0}:bv[8]` are the same choice. Two goals whose time tests both
name that step share it too. Tau answers a question when the answer is
independent of that choice.
For example, `sat {5}:bv[8] / {0}:bv[8] = {1}:bv[8]` is refused. Negating
the comparison still leaves the choice open. Comparing the quotient
with itself by equality holds for every choice.

A controller asked to output `i1[t] / i2[t]` needs to know what to do when
`i2[t]` is zero. To require output zero in that case, write

```
realizable always (i2[t] = 0 ? o1[t] = 0 : o1[t] = i1[t] / i2[t])
```

A formula that says so holds no quotient by zero any more: at `i2[t]` zero
its truth does not depend on one, and it is read as if every quotient had a
value. Give the streams their bitvector types in their declarations or at their
first uses. Replace `o1[t] = 0` with `T` to allow any output at zero.
A nonzero divisor such as `x | {1}:bv[2]` needs no extra case.

The question includes the bodies of the predicates it calls. An unused
argument can have an unknown value. For a join `fex x t` or meet `fall x t`,
cover a divisor that can vanish at a value of `x` before relying on the
comparison. A term on its own, such as `n 0 / x:bv[2]`, has no surrounding
formula to cover zero and is refused. A formula kept in history can still
be used in a question that covers zero. When simplification could lose
that choice, `n`, `qelim` and the normal forms other than `nnf`, which keeps
each comparison, keep the typed formula and say why. `solve --min`
and `solve --max` answer where the least or greatest solution is the same for
every quotient.

A value of type `tau` is a set of programs on its own, and the text around it
cannot cover zero inside it. One that depends on a quotient at zero, such as
`{ {5}:bv[3] / 0 = 0 }:tau`, is refused where a comparison asks for it, also when
it is typed in during a run. If it reaches revision as an update, the
update is refused and the run continues.

A cast from a floating-point type still needs a number that fits the
target type at every value of a join or meet (see [Floating point](#floating-point)).
For example, `(fex x:bv[2] (bv[2]) (f16) x) = {3}:bv[2]` holds because
all four numbers survive the round trip.

**History.** A history reference stands for the text of its entry. A line that
uses `%1` means what it would mean with that text in parentheses, typed under the
`overflow`, `rounding` and `ltl-semantics` in force: as a whole argument (`sat %1`), inside a
formula (`sat (%1) && ...`), inside the braces of a constant
(`sat { %1 }:tau != 0`) and in a value typed to a run. So `x:bv[2] + {1}:bv[2] = 0`,
stored under `overflow on`, says there that `x` is 3, and is false for every `x`
under `overflow off`. A text that the mode refuses is refused as that line. A constant
of type tau that says its own mode is typed in that one. A line that was typed stands
for what was typed, also in the braces of a constant and beside `-`, `&&&` and `|||`,
though over infinite traces it is shown with its reads ahead moved back. The entry
itself does not change. Its variables stay its own: a quantifier written around `%1`
does not bind them, and a name read under `charvar off` stays one name in a formula.
If you typed `abs(x)`, a later definition of `abs` with one argument
applies to that call. Tau may display `x & {-0.0}:f16'` as `abs(x)`,
`x ^ {-0.0}:f16` as `-x`, and `x < {0.0}:f16` as
`signbit(x)`. When Tau reads an entry again, even in another mode
or inside a quotation, only the calls you wrote take a new definition.
For example, in `abs(x) = y & {-0.0}:f16'` a new definition of `abs` applies
only on the left, even if both sides display a call. The same holds
for `signbit` beside a comparison.
This also applies to an expression stored by `whatis`, a selection,
and the result of substitution or instantiation. The selected part keeps
the types it acquired in the whole expression. A replacement keeps the
type it acquired at the match, and its free variables stay free.
For a free function in a stored answer see
[Functions and predicates](#functions-and-predicates).

**A line of several commands.** Its commands run one by one, as under
"Basic REPL commands": each is typed in the mode and the state the
commands before it left, after an `overflow on|off` or a `reset` among
them as after any other command. A command refused when it is typed or
run, or one that names a history entry that does not exist, does not stop
the commands after it, unless `--error-quits` is set. A line that does not
parse runs none of its commands.

### Exact (widened) arithmetic mode

Under `overflow on` arithmetic is *modular*: intermediate results wrap silently at the
operands' declared width, so a computation that must not overflow has to be
reasoned about with the guard patterns of
[checked and saturating arithmetic](#overflow-checked-and-saturating-arithmetic), or, for addition and
subtraction only, with its `min`/`max` idiom. Tau
also offers an opt-in **exact (widened) arithmetic mode** that instead
computes each atomic formula's arithmetic exactly, as over the naturals, at
whatever width is needed to avoid any overflow, and truncates only once, at
the point where a result is actually stored. Under this mode the
checked-multiplication gap admitted there disappears: `min(i1*i2, K)`
becomes a correct, guard-free saturating multiplication.

The mode is about `bv[n]`: the arithmetic of `int[n]` stays modular under it,
and is exact under `overflow off`. A signed value cast to `bv[n]` is a value of
`bv[n]` like any other, and what is computed with it there is exact.

The mode is off by default and changes nothing when disabled. Turn it on
with:

* the command line options `--bv-widening` (enable the mode; disabled
  by default) and the retired `--bv-max-width <n>` (it has no effect: the
  mode computes up to the widest bitvector type, `bv[65535]`). Both apply
  whether Tau is run as a REPL or given a specification file directly.
* the matching REPL options `bv-widening` (on/off, `set bv-widening on`) and
  the retired `bv-max-width` (numeric, `set bv-max-width <n>`, no effect; `0`
  sets the default 65535 again); the C++ API sets them by name, like `bv-case-split`.

**Semantics.** For every bitvector atomic formula (an equality, a
comparison, an interval), the mode computes, bottom-up, the minimum width
`W` at which none of the atom's arithmetic can overflow:

| Node                                     | Needed width                                               |
|------------------------------------------|------------------------------------------------------------|
| variable, stream, constant               | the atom's own declared or inferred width `w` (a leaf's own type is not consulted separately) |
| a cast `(bv[n]) a`                       | `n`: what stands under it is computed as without the mode   |
| `a + b`                                  | `max(width(a), width(b)) + 1`                               |
| `a - b`                                  | `max(width(a), width(b))`                                   |
| `a * b`                                  | `width(a) + width(b)`                                       |
| `a / b`, `a % b`                         | `width(a)` (a quotient or remainder never exceeds the dividend; a quotient by 0 is `2^width(a) - 1`, the largest value of that width) |
| `a << k` (`k` a constant, or an expression of constants such as `{1} + {2}`) | `width(a) + k`                  |
| `a >> k`, `a >> v` (either kind of shift right) | `width(a)`                                          |
| `a << v` (`v` a variable)                | `width(a)` — see caveat below                              |
| `min(a, b)`, `max(a, b)`                 | `max(width(a), width(b))`                                   |
| `&`, `\|`, `^`, `'`, `!&`, `!\|`, `!^`   | `max` of the operand widths — run at `W` like everything else, see caveat below |

`W` is the largest of these over the whole atom. Every leaf is upcast once
to `bv[W]` by zero-extension and every operator is retyped `bv[W]`; there is
no interior truncation anywhere. A quotient by 0 is the largest
value of its dividend's width rather than all ones of `W`, so
`x:bv[3] / y` is 7 for `y = 0` in every atom, as `x / {0}:bv[3]` is, and the
`+` in `(x / y) + {1}` never wraps. Every other quotient is exact, also where
the dividend takes its value at `W`: `x' / {1}` is `x'`. The only place a result is ever cut back
down is an equality or a disequality with exactly one bare variable/stream
side: there, the *other* side is computed at `W` and then cast
down, truncating, to the variable's own declared width — so
`o1[t] = i1[t] + i2[t]` still stores the same wrapped sum as in the default
mode, while `o1[t] = min(i1[t] + i2[t], K)` lets `min` see the exact,
unwrapped sum before it clamps. A side that the laws of the algebra make a bare
variable when the formula is read is one too: `y | y`, `y''`, `y & 1`,
`min(y, y)` and `y << 0` are `y`, so `x * {2} = (y | y)` is cut as
`x * {2} = y` is, while `y + {0}` and `y * {1}` are a sum and a product,
compared exactly. A comparison, an interval, or an equality
between two compound expressions is instead extended on both sides and
compared or equated exactly, with no truncation at all — this is where the
mode is most visible: `i1*i2 <= c` stops wrapping.

**The mode changes what formulas mean.** Widening is not a faster or more
precise way of answering the same question: it rewrites every atom into a
different formula, one over exact arithmetic, *before* any decision
procedure sees it, so satisfiability, validity, normalization, `solve`, and
the realizability of a specification are all decided for that rewritten
formula. A formula whose truth depends on wrap-around can therefore flip
its answer when the mode is switched on:

```
sat ex x:bv[4] (x:bv[4] << {4}:bv[4] != {0}:bv[4]).

  modular                        ->  F   (a 4-bit value shifted left by 4 is always 0)
  widened (--bv-widening)        ->  T   (the shift runs at W = 8: 1 << 4 = 16 != 0, so x = 1 works)

valid all x:bv[8] (x:bv[8] + x:bv[8] >= x:bv[8]).

  modular                        ->  F   (128 + 128 wraps to 0 < 128)
  widened (--bv-widening)        ->  T   (the sum runs at W = 9 and never wraps)

n x:bv[4] << {4}:bv[4] = {0}:bv[4]

  modular                        ->  T
  widened (--bv-widening)        ->  { 16 }:bv[8]*(bv[8]) x:bv[4] = 0
```

Neither answer is wrong; they answer different questions. The modular
answer is the one for the formula as written over `bv[4]`/`bv[8]`, and the
widened answer is the one for its exact-arithmetic reading. So the mode
must be chosen for a specification as a whole, not toggled around
individual queries, and a wrap-around that a specification *relies on*
(a mask computed by shifting, a counter meant to roll over) has to be
pinned with an explicit cast, which the mode leaves untouched:
`sat ex x:bv[4] ((bv[4]) (x:bv[4] << {4}:bv[4]) != {0}:bv[4]).` answers
`F` in both modes. The only construct that keeps its modular meaning on
its own is the truncation described above:
`always (o1[t]:bv[4] = i1[t]:bv[4] << {4}:bv[4] && o1[t] != {0}:bv[4])` stays
unsatisfiable with the mode on, because the shifted value is cut back to
4 bits when it is stored in `o1[t]`.

**Which commands see the mode.** The widening pass runs at the entry of the
normalizer, after definitions have been expanded, so a command decides the
widened formula exactly when it normalizes its argument. Everything else
handles the formula as written, in modular arithmetic, even with the mode
on:

| Command                                                          | Widened | Notes                                                                 |
|------------------------------------------------------------------|---------|-----------------------------------------------------------------------|
| `normalize` / `n` on a formula                                    | yes     | prints the elaborated atoms with their casts; the result is a fixed point (`n %1` returns it unchanged) |
| `sat`, `unsat`, `valid`                                           | yes     | on formulas and on specifications alike                               |
| `solve`                                                          | yes     | the assignment is searched for in the widened atoms                   |
| `run` / `r`, a specification file, runtime updates                | yes     | every execution step normalizes the current specification, see below |
| `qelim`                                                          | yes     | it decides the quantifiers of the widened atoms                       |
| `realizable`, `unrealizable`                                      | yes     | the verdict is the one of the widened formula, see below              |
| `dnf`, `cnf`, `nnf`, `mnf`, `pnf`, `subst`, `inst`                | no      | these transform the tree without normalizing it                       |
| a bare term, a history entry                                      | no      | there is no atom to widen; the tree is stored as parsed               |

```
qelim ex x (x:bv[8] * { 16 }:bv[8] = { 0 }:bv[8] && x != { 0 }:bv[8]).

  modular                        ->  T   (x = 16: the product wraps to 0)
  widened (--bv-widening)        ->  F   (as sat below)

sat ex x:bv[8] (x * { 16 }:bv[8] = { 0 }:bv[8] && x != { 0 }:bv[8]).

  modular                        ->  T
  widened (--bv-widening)        ->  F   (the product runs at W = 16 and is never 0 for x != 0)

solve --bv[8] (x:bv[8] * { 16 }:bv[8] = { 0 }:bv[8] && x != { 0 }:bv[8]).

  modular                        ->  x := { 240 }:bv[8]
  widened (--bv-widening)        ->  no solution
```

The split matters when commands are chained through the history: a
non-normalizing command such as `dnf` leaves its atoms in place, in modular
arithmetic, and the next normalizing command that receives them widens them.

**Normalization.** `n` is the command that shows what the pass did: each
leaf appears under its zero-extending cast, every operator is retyped, and
such an equation keeps its truncating outer cast. Three details of the printed
form are worth knowing:

* A constant sum, product or shift left is not folded while the mode is
  on, so `n { 16 }:bv[8] * { 16 }:bv[8]` prints the product itself instead
  of `0`, and `n { 1 }:bv[8] + { 1 }:bv[8]` the sum. Inside an atom the
  same product is computed exactly: `n { 16 }:bv[8] * { 16 }:bv[8] <=
  { 200 }:bv[8]` is `F` with the mode on and `T` without it, while
  `n x:bv[8] = { 16 }:bv[8] * { 16 }:bv[8]` is `x = 0` in both modes,
  because the equation truncates the exact 256 back to 8 bits.
* More generally, a simplification that would change the width an atom is
  computed at, or a value that depends on that width, waits until the atom
  is widened, and is then made at `W`: an atom is decided as written.
  `x + 0` keeps the bit its `+` needs, `(x + y) | (x + y)'` is the top of
  `W`, not of the declared type, and `x:bv[8] + y:bv[8] > {255}:bv[8]`
  stays a comparison of the exact sum. So fixing a variable to a constant
  changes no verdict: `({200}:bv[8] + {0}:bv[8]) - {201}:bv[8] = {255}:bv[8]`
  and `x:bv[8] = {0}:bv[8] && ({200}:bv[8] + x) - {201}:bv[8] = {255}:bv[8]`
  are both `F`, the subtraction wrapping at `W = 9` in both. A bare term,
  which has no atom to widen, keeps such arithmetic as written:
  `n x:bv[8] + 0` prints `x+0`.
* An atom that needs no bit more than its type has is computed modulo `2^w`.
  Where the result writes it with other operators, its sides keep that width
  under a cast: `n y:bv[2] < x:bv[2] - {3}:bv[2]` prints
  `y < (bv[2]) (x:bv[2]+{ 1 }:bv[2])`, since `x+{ 1 }` alone would be read as
  the exact sum.
* Definitions are expanded first and widened afterwards, so a call whose
  body carries the arithmetic is widened like inline arithmetic: with
  `fn(a:bv[8]) := a * a.`, `n fn(x) <= { 200 }:bv[8]` prints
  `(bv[16]) x:bv[8]*(bv[16]) x:bv[8] < { 201 }:bv[16]`. A call that is *not* expanded
  is an opaque subterm and leaves its atom modular, see below.

**Execution.** The interpreter normalizes the current specification at
every step — the initial specification, its expanded definitions, and any
update merged at runtime — so with the mode on each step is solved over the
widened atoms. Inputs are read at their declared width and outputs are
stored at theirs: an output equation has this form, so the value that
reaches the stream is always truncated to the stream's width, exactly as in
the default mode. What changes is everything that sits *between* the
arithmetic and the store — a comparison guard, a `min`/`max`, a division —
which with the mode on sees the exact intermediate value. Two runs on `bv[8]` inputs
`16, 200, 3`:

```
always o1[t]:bv[8] = i1[t]:bv[8] * { 16 }:bv[8].

  modular                        ->  0, 128, 48    (256 and 3200 wrap on the way into o1)
  widened (--bv-widening)        ->  0, 128, 48    (same: the assignment truncates the exact product)

always ( (   i1[t]:bv[8] * { 16 }:bv[8] <= { 200 }:bv[8] && o1[t]:bv[8] = i1[t]:bv[8] * { 16 }:bv[8] )
      || (   i1[t]:bv[8] * { 16 }:bv[8] >  { 200 }:bv[8] && o1[t]:bv[8] = { 200 }:bv[8] ) ).

  modular                        ->  0, 128, 48    (the guard compares the wrapped product, so it never fires)
  widened (--bv-widening)        ->  200, 200, 48  (the guard sees 256 and 3200 and clamps)
```

A runtime update goes through the same normalization when it is accepted,
so its widened form is what gets merged and printed. With `always u[t] = i1[t]`
running and `always o1[t]:bv[8] = min({ 16 }:bv[8] * { 16 }:bv[8], { 200 }:bv[8])`
proposed on `i1`:

```
  modular                        ->  u[0] := always o1[t]:bv[8] = 0              then o1[1] := 0
  widened (--bv-widening)        ->  u[0] := always o1[t]:bv[8] = { 200 }:bv[8]  then o1[1] := 200
```

A proportional value is the everyday case of this: `( i1[t] * 5 ) / 100`
wraps at the operand width in the default mode as soon as `i1 * 5` exceeds
the maximum, while with the mode on the product is formed at twice the
width, the quotient is exact and — a quotient never needing more bits than
its dividend — the final truncation into the output is lossless. At
`bv[24]` with `i1 = 3355444` the default mode stores `0` and the widened
mode stores the exact `167772`.

Realizability follows the same reading: whether a specification is accepted
for execution or rejected (`Tau specification is unsat`) is decided for its
widened formula. Inputs are universally quantified, so a constraint on an
input that only holds without wrap-around is rejected in the default mode
and accepted with the mode on:

```
always (o1[t]:bv[8] = { 1 }:bv[8] && i1[t]:bv[8] * { 2 }:bv[8] >= i1[t]:bv[8]).

  modular                        ->  Tau specification is unsat   (i1 = 128 doubles to 0 < 128)
  widened (--bv-widening)        ->  o1[0] := { 1 }, o1[1] := { 1 }, ...  (the product runs at W = 16, so it always holds)
```

Conversely a specification that is only satisfiable thanks to a wrap-around
is rejected with the mode on:

```
always (o1[t]:bv[8] * { 16 }:bv[8] = { 0 }:bv[8] && o1[t]:bv[8] != { 0 }:bv[8]).

  modular                        ->  o1[0] := 16                 (16 * 16 = 256 wraps to 0)
  widened (--bv-widening)        ->  Tau specification is unsat  (no nonzero 8-bit value has a zero exact product)
```

The setting is global to the process (`--bv-widening`/`bv-widening`) and is
read at each normalization, so choose it before a specification is built
and keep it for the whole run rather than switching it between steps.

**Caveats.**

* Subtraction still wraps on underflow: `-`'s needed width never grows on
  its own (`max(width(a), width(b))`), so an underflowing subtraction still
  wraps, just at `W` rather than at the base width when it sits above an
  already-widened operand. Guard it exactly as in the default mode, with
  `a >= b`.
* A variable-amount left shift is the one operation the mode cannot bound:
  accounting for every possible shift amount could need up to
  `w + 2^{w_v} - 1` bits, so `a << v` for a variable `v` still executes at
  `W` and can still wrap there. A constant-amount shift, `a << k`, is fully
  accounted for and exact.
* Complement and the other negating bitwise operators (`'`, `!&`, `!|`,
  `!^`) act at `W`, not at the operand's own declared width, because every
  operator in the atom runs at the atom's computed width. So `x'` means
  `2^W - 1 - x`, not the base-width complement zero-extended — meaning the
  saturating idiom `min(i2, i1')` of [checked and saturating arithmetic](#overflow-checked-and-saturating-arithmetic) does not mean
  "clamp against `i1`'s own maximum" once `i1'` is computed at some wider
  `W`:

  ```
  sat ex x ((x:bv[8] * { 255 }:bv[8])' <= { 200 }:bv[8]).

    modular                        ->  T   (x = 1 gives complement 0 <= 200)
    widened (--bv-widening)        ->  F   (the complement is computed at W = 16, always >= 510)
  ```

  If a specific width is intended, pin it explicitly with a cast, exactly
  as in the default mode:

  ```
  (bv[8]) i1[t]:bv[8]'          # the base-width (8-bit) complement, regardless of the surrounding computation's width
  ```

  A cast is always a boundary for this pass: whatever it wraps is left
  untouched — it computes exactly as it does in the default mode, at its
  own widths — and its result enters the surrounding widened computation at
  the cast's declared width, recovering its default-mode meaning even with the
  mode switched on — e.g. adding the cast to the query above,
  `sat ex x ((bv[8]) (x:bv[8] * { 255 }:bv[8])' <= { 200 }:bv[8]).`, answers
  `T` again with `--bv-widening` still on.

**Payoff.** With the mode on, the two saturating patterns that need a
branch in the default mode — and the checked multiply that needs one no
matter what, per the admission above — both collapse to a single `min`:

```
always o1[t]:bv[8] = min( i1[t]:bv[8] + i2[t]:bv[8], { 200 }:bv[8] ).   # guard-free saturating +

  200 + 100  ->  200   (exact sum 300 does not fit under {200}, so min clamps to it)
  200 + 100  ->  44    (default mode: the sum itself already wrapped to 44 before min ever ran)
```

```
always o1[t]:bv[8] = min( i1[t]:bv[8] * i2[t]:bv[8], { 200 }:bv[8] ).   # guard-free checked *

  16 * 16  ->  200   (exact product 256 does not fit under {200}, so min clamps to it)
  16 * 16  ->  0     (default mode: the product itself already wrapped to 0; no post-hoc min can recover it)
```

The second pattern is the one this section opened by ruling out: with the
mode on, the multiplication itself never wraps, so `min` sees the real
product and the checked multiply, impossible without the mode, becomes an
ordinary guard-free expression.

**Opaque subterms.** An atom containing a subterm the width computation
does not understand — a function or predicate call, a capture — is left
exactly as written, in modular semantics, with no diagnostic: the mode
widens only atoms whose arithmetic it can see through completely. Expand
such calls (or rewrite the atom without them) if it must be exact.

**Cap.** `W` is bounded by the widest bitvector type, `bv[65535]`; a
formula that would need a wider computation fails cleanly instead of
growing without bound. Exceeding it reports an error, and the command gives
no answer:

```
bv-widening: required width exceeds the widest bitvector type (limit=65535 width=80000)
```

`sat`, `valid` and the other decisions print no verdict, and a `run` or an
update of a specification that would exceed the cap is refused with the same
error. The cap is the widest bitvector type, `bv[65535]`; the option
`bv-max-width`, which used to lower it (1024 by default), is retired and has
no effect. A shift by a written amount is not held to the cap when no side
of its atom depends on the width it runs at (no `-`, `/`, complement or
shift by a variable outside a cast): the amount moves down to a gap past
every other bit of the atom, which keeps what the atom says, so with
`bv-widening` on
`sat ex x x:bv[64] << {18446744073709551615}:bv[64] != 0` is `T` (off, the shift
wraps at 64 bits and it is `F`). Otherwise a
shift whose exact width does not fit in 64 bits is past the cap, and its
error gives no width.

**Cost.** Widening a product under a quantifier can make the decision
expensive. For example, in
`valid all x all y ((x:bv[64]*y:bv[64])/y = x || y = {0}:bv[64])`
the product grows to 128 bits. The width cap also applies under quantifiers.

The guard idioms of [checked and saturating arithmetic](#overflow-checked-and-saturating-arithmetic) are for the default mode. With the
exact mode on, the constant threshold and the two forms of the subtraction stay
correct. The two forms of the saturating addition and the round-trip test
`(a * b) / b = a` do not: they look for a wrap that the exact computation no
longer has, and the value stored is cut all the same, so `16777215 + 100` gives
`99`. Write the `min` with the bound, as above, instead. [`demos/demo_2.4-exact_bitvector_arithmetic.tau`](demos/demo_2.4-exact_bitvector_arithmetic.tau)
walks through the mode interactively, including the cap and a saturating
stream accumulator.

### Precedence of term operations

The order of *all* term operations, bitvector and Boolean alike, is the
following (from higher precedence to lower):

```
' > { (bv[n]), - } > & > ^ > | > !& > !^ > !| > { %, *, / } > { -, + } > { <<, >> } > fex > fall
```

`(bv[n])` stands for every cast, `(int[n])` and `(f32)` too. The `-` beside it is
that of one term, `-x`: `-x & y` is `(-x) & y`, and `-x'` is `-(x')`. The three
other groups in braces are shared precedence levels. `%`, `*` and `/` sit together
at one level, binary `-` and `+` at the next, and `<<` and `>>` at the last.
Operators of one level chain left to right, so `a + b - c` parses as
`(a + b) - c` and `a * b / c` as `(a * b) / c`. Parenthesize whenever the
intent is not obvious.

## **Functions and predicates**

Another key concept in the Tau Language are functions and predicates. They are given
by the following grammar where `function_def` defines the syntax for a function
and `predicate_def` defines the syntax for a predicate:

```
function_def      => function ":=" term
function          => head [":" type]
predicate_def     => predicate ":=" formula
predicate         => head
head              => name [ "[" index ("," index)* "]" ] "(" [ parameter ("," parameter)* ] ")"
parameter         => variable [":" type]
index             => nonnegative_integer | variable
```

where `name` is the name of the function or predicate (it has to be a sequence of
letters, digits and `_`, starting with a letter), `formula` is one formula as in
[Tau specifications](#tau-specifications), without definitions of its own, `type` is the type of the arguments or
the function itself (see [Type System](#type-system)). Only a call in the
body can subtract a number from an index bound by the head.

A number in an index, like a step, an offset, a width or a count anywhere in
a specification, is at most 1073741823, half the range of a 32-bit signed
integer, so that a sum of two of them is exact; a larger one is refused with
`numeric literal is out of range`.

Simple examples of function definitions are
```
union(x, y, z) : sbf := x | y | z
intersection(x, y, z) :sbf := x & y & z
bf(a, b, x) : tau := ax | bx'
```
while sample predicate definitions are
```
bottom(x) := x = 0
not_atom(x : tau) := ex y y < x && y != 0
chain(x,y,z) := x < y && y < z
```

An argument written as a bare `0` or `1` has the type of the parameter it is
passed to, as an untyped constant in an atomic formula has the type of the
atom. With `peq(a:sbf, b:sbf) := a = b`, the call `peq(x:sbf, 1)` is
`x:sbf = 1`. A parameter typed `tau` reads it as `tau`, and so does one that neither the
definition nor a call gives a type.
An annotated constant keeps its own type: `peq(x:sbf, 1:bv[4])` is refused,
as `x:sbf = 1:bv[4]` is.

A parameter that stands only in the brackets of stream reads and time constraints is a
time, and the call gives it the time variable: after `off(n) := o1[n] = 0`,
`always off(t)` says `always o1[t] = 0`. It takes no value: `off(0)` is refused, and
step 0 is written `o1[0] = 0`. Nor does the index of a recurrence: after
`at[n](x) := o1[n] = x`, `at[2](0)` is refused. No other parameter takes the time `t`,
which is no value of an algebra, and no function is applied to it:
`ex g:sbf always g(t) = 0` is refused too. A free `t` written with a type is a variable,
and so is then every other free `t` outside the brackets: after `p(x:sbf) := x = 0`,
`t:sbf = 0 && always p(t)` says `t:sbf = 0`. A command that decides or runs a sentence
refuses such a free `t`, also where the definition does not read what the call gives it.

A specification can carry definitions of its own, written before its main
formula. A later definition of a head there replaces an earlier one, and two
heads that differ only in the names of their parameters are one head. A
specification's own definition of a head is nearer to its calls than a
definition of the same head given in the REPL session (see
[Functions, predicates and input/output stream variables](#functions-predicates-and-inputoutput-stream-variables))
or registered through the API (`get_definition`), so its calls reach its own
definition: after `rd_z(x) := x = 0` in the REPL,
`sat rd_z(x) := x = 1. rd_z(1).` gives `T`. It holds for that command alone and is
forgotten afterwards.

A head takes only variables as its arguments, each with or without a type,
as the grammar above says. A definition whose head holds anything else, a
constant (`p(0) := F`, `p({x}:sbf) := T`, `f({1}:bv[8]) := ...`), a stream
read (`p(o1[0]) := T`), a call or a compound term (`p(x') := T`), is refused
where it is defined, in the REPL, in a specification and through the API,
with an error that names the head. Such a head would define the function or
predicate case by case, and the cases may conflict only when a call is
evaluated, or describe no function at all: if `a < b < c`, no function the
algebra expresses can have `f(a) = f(c) = 0` and `f(b) = 1`. Write the case
split in the body as a condition instead, `p(x) := x != 0` for `p(0) := F`
beside `p(x) := T`, or use a recurrence, whose cases are told apart by their
index (`p[0](x)`, `p[n](x)`).

A head may repeat a variable (`h(x, x) := T`) beside a catch-all rule. Such a
head takes a call where the two arguments are equal, and leaves the others to
the catch-all: `h(0, 0)` takes `h(x, x)`, `h(0, 1)` the catch-all. Equal means
equal in value and not in text: `h(a & b, b & a)` takes `h(x, x)`, and
`h(a, a')`, whose arguments differ whatever `a` is, the catch-all. A call is
short for its body, so the calls in the arguments are written out first, and a
fixed point there is calculated: with `f(z) := z'`, `h(f(1), 0)` is `h(0, 0)`.
Outside the calculation of a fixed point, a call whose arguments there are equal
for some values of what they read and different for others is refused. This
includes `h(a, b)`, `h(i1[t], 0)`, `h(<:c>, <:d>)`, and
`h(u(0), 0)` while `u` has no definition. Which rule applies to it depends on
the values. So is one with an operator there
(`hemi({p} -> {q})({p})`, which is `{q}`), unless the two arguments are the same
text, and a call of another definition that hands such arguments on (`q(z)`
under `q(x) := h(x, 0)`, or `q(x) := all y h(y, x)`). `q(x) := h(x, x)` hands
on equal ones, and `valid all y q(y)` is `T`. In the steps of a fixed point such an argument
is brought to its value first: `k[n](x) := g[n](k[n-1](x), 1)` beside `g[n](x, x) := 1` takes
`g[n](x, x)` at each step at which `k` was 1 at the step before.

After [tuple arguments](#tuples) have been expanded, the more specific
of two matching heads applies,
whatever the order of the definitions: `f[0](x)` before `f[n](x)`, `h(x, x)`
before `h(x, y)`. In general the head with fewer index variables applies
(`f[n,n](x)` before `f[n,m](x)`), then the head that repeats more parameters,
and on a tie the one defined first.

Every command that decides a formula (`sat`,
`unsat`, `valid`, `lgrs`, `realizable`, `unrealizable`,
`unrealizable_core`, `explain`, `ltl`, `run`, `tau gen` and `tau compile`, and
the API's decisions, revisions and preferences) refuses a call that no
definition or quantifier supplies. For a lone unresolved call the message is
`unresolved function or predicate symbol: no definition applies to it`,
naming the call, before it decides anything:
`realizable G (i1[t]:bv[8] = 1 -> F q(o1[t]:bv[8]))` gives that error for
`q(o1[t]:bv[8])`. For a call that stands as a value, as in `sat f(0) = 1:sbf`, the
message names both ways out: define `f`, or bind it as a function with `ex f` or
`all f`. A direct cycle can report "a call of a definition comes back to
itself with the same arguments, so it has no value". An unresolved call
can instead report that its definition "needs the value that it defines".
A call that falls away while the text is read gives no error.
For example, `valid all x:sbf (p(x) <-> p(x))` gives `T`. Both sides are
the same. A call beside `|| T` or `&& F` can fall away too.
An unknown name can instead be a free function in
[`solve`](#solve). A definition of the same name with the wrong
number of arguments still makes the call an error.
A function given its own type, as in
`g:bf<sbf>[1->1](b)`, is already a variable.

For `normalize`, `qelim` and `mnf`, a call without a type or definition initially
stands for one letter. If a quantifier would remain over an argument,
Tau tries again with the
name as a free Boolean function. All its calls must agree on one number
of arguments and one Boolean algebra for arguments and result. The name
cannot also stand for an ordinary variable. A predicate or a function
over an order such as `qlt` needs a definition for this step.
If the inferred function still takes a quantified argument across time,
`normalize` reports a type error. For example, in
`n ex x:sbf G (f(x) = o1[t]:sbf)` the same x has to work at every step.
Write the function type or use `qelim` for a partial result with a warning.
An equation can remove the quantifier before this is needed.
For example, `ex b:sbf (p(b) && b = a:sbf)` becomes `p(a)`.
A moving read cannot be substituted this way into a predicate whose
definition could read the argument at other steps.

For the values that determine a Boolean function see
[What the functions are](#what-the-functions-are).
For example, `qelim ex b:sbf g(b) = a` says that `a` lies between the meet
and the join of `g(0)` and `g(1)`. Repeated arguments and complements
share one choice. For `g(x,x')` the two calls are `g(0,1)` and `g(1,0)`.
For `g(x & a,x & b)` they are `g(0,0)` and `g(a,b)`. Each independent
choice doubles the number of combinations before simplification.

The first call in the answer shows a
non-default type on the name. For example, `n ex x:sbf f(x) = 0` gives
`f:bf<sbf>[1->1](0)f(1) = 0`, up to the order of the factors.
Over `tau` the name stays bare and a call can show the type after its
arguments, as in `f(0):tau & f(1) = 0`. This supplies the type if you
pass the answer to `solve`.

A later definition also applies when you reuse an answer such as `%1`.
For a free function in that answer the definition must be a Boolean
function of the same type. `f(x:sbf):sbf := hemi({p}:sbf -> {q}:sbf)(x)` applies an operator
to its argument, and `f(x:bv[4]):bv[4] := x + {3}` does arithmetic, so with one of them
`%1` is refused, and the question is to be typed again.

A definition is a formula, true or false (`p(x:sbf) := x = 0`), or a value
(`f(x:sbf) := x'`), and a call of it stands where one of its kind can:
`sat ex y:sbf p(y)` and `sat ex y:sbf f(y) = 0`. The other way round is
refused, in every command: `sat ex y:sbf p(y) = 0` and `normalize p(y:sbf) = 0` with "its
definition is a formula, true or false, and the call stands where a value is
expected", and `sat ex y:sbf f(y)`
with "takes a formula, and a value follows it". Of a value below a connective
(`normalize f(y:sbf) && y = 0`) the message is "is a value, and a formula compares
values".

Furthermore, it is supported to define a function or a predicate by means of a
recurrence relations. Let's see a small example for such a function definition:
```
rotate[0](x,y,z) : sbf := x & y | z
rotate[n](x,y,z) : sbf := rotate[n-1](y,z,x)
```
As can be seen `rotate[n](x,y,z)` is defined in terms of `rotate[n-1](y,z,x)`. Together
with the initial condition `rotate[0](x,y,z)`, `rotate[k](x,y,z)` can be calculated for any positive
number `k`, and essentially rotates the arguments counterclockwise until reaching `rotate[0](...)`.

A similar but more complex example for predicates is
```
f[0](w,x,y,z) := x & { G o1[t] = 0 } != 0
f[n](w,x,y,z) := f[n-1](x,y,z,w)

h[0](w,x,y,z) := f[0](w,x,y,z)
h[n](w,x,y,z) := h[n-1](w,x,y,z) && f[n](w,x,y,z)
```
As a result, calling `h[3](w,x,y,z)` checks that each of the arguments `w, x, y, z`,
read as a set of programs, has a program that keeps `o1` at 0.

As can be seen, recurrence relations can also refer to other recurrence relations.
A rule may call any index, of its own relation or of another, a later one too: with
`g[n,1](x) := T` the rule `g[n,0](x) := g[n,1](x)` gives `n g[2,0](x)` the value `T`. An
index of a call is a number, an index of the head, or such an index less a number.
A call that no rule covers can remain as written. In a separate example with
`g[1,n](x) := g[n-1,0](x)`, `g[1,1](x)` is `g[0,0](x)` and `g[1,3](x)` is
`g[2,0](x)`, which stays as it is. The REPL can store a rule with a shifted
head such as `g[0,n-1](x)` or even `g[0,n-0](x)`. A command that calls
the definition is refused.

An indexed rule is a condition or a value at one step. A temporal operator
in its body is a syntax error. This includes fixed indexes such as `r[0]`
and all spellings of always, sometimes, until, release, weak until, since,
trigger, once and historically. The restriction follows calls through
definitions. If adding or replacing a definition would introduce an
operator into an existing recurrence, that statement is refused and the
previous definitions stay in force.

Put the operator around the call, as in `G r(1)`, or in a definition
without an index that the recurrence does not call. Stream reads such as
`o1[t]`, `o1[t-1]`, `o1[t+1]`, `o1[t+1*]` and `o1[0]` and conditions such
as `[t > 0]` are allowed. A program inside braces, as in
`x = { G (o1[t]:sbf = 1) }:tau`, is a value. Its operators belong to that
program.

Every variable index in the body of a definition must be bound by an index in
its head: `f(x) := r[n](x)` is refused with "Definition cannot use the relative
offset: its head declares no offset to bind it", so give the head an offset,
`f[n](x) := r[n](x)`, or use a fixed index.
A relative index can match where its steps back stay at 0 or above. The
[usual order of heads](#functions-and-predicates) applies. A needed
cycle with the same arguments is refused, as when `f[n]` calls `g[n]` and
`g[n]` calls `f[n]`, or with `f[n](x) := f[0](x)` and no separate base case.
A rule may call its own index with different arguments. With
`f[n](x:bv[8]) := x = {0} || f[n](x - {1})`, both `n f[5]({3}:bv[8])`
and `n f({3}:bv[8])` give `T`. Expansion can also continue indefinitely.
Set `time-limit` or `memory-limit` to bound the command.
`-P, --max-def-passes` is retired and has no effect.

To ask for a fixed point during normalization, omit the index. In a call with
several indexes, leave empty [each place that the fixed point goes over](#several-indexes).
```
name "(" [ term ("," term)* ] ")" [":" type] [ "fallback" fp_fallback ]
```
For example, for the recurrence `h` above, type `normalize h(x,y,z,w)`.
A definition without an index can have the name and the number of arguments of a
recurrence. The one stated later then has the calls without an index: `h(x) := ...` after
`h[0](x)` and `h[n](x)` takes them from the recurrence, which keeps the calls with an index,
and a rule of the recurrence stated after `h(x)` removes `h(x)`, with a warning in the REPL.
A relation with a type takes it on the call: after the `rotate` rules above,
`rotate(x,y,z):sbf` is a fixpoint call, while `rotate(x,y,z)` is refused with "the
call disagrees with the argument types of its definition". A call without arguments needs
no type.
The calls in the arguments of a fixpoint call are expanded first: after
`c(z) := z'`, `normalize h(c(x),y,z,w)` is `normalize h(x',y,z,w)`. A fixpoint
call that a rule brings in, as `w[n](x) := s[n-1](h(x))` does, counts with its
value as well when the steps are compared. If a missing definition or an
uncovered index can change whether there is a loop or which answer the
fallback selects, normalization keeps the fixed point call with its
`fallback` and a decision refuses it. A loop independent of the missing
value still takes its fallback. For example, after `g[n](x) := !g[n-1](x)`,
`normalize g(x)` gives `F`.

<a id="several-indexes"></a>
**Several indexes.** Write a comma for each place between the brackets. A place left
empty asks for the fixed point over that index:

* `y[n,](x)` is the fixed point over the second index in row `n`,
* `y[,5](x)` is the one over the first index, with the second at 5, and
* `y[,](x)` takes both, the last empty place innermost. Round `i` is `y[i,](x)`, the
  fixed point of the whole row `i`.

For example, after `g[0, 0](Y) := Y = 0` and `g[n, 0](Y) := g[n-1, 0](Y)`,
`normalize g[,0](Y)` gives `Y = 0`, the value of `g[i, 0](Y)` at every `i`. A call
`g(Y)` is refused there, since it does not say what the second index is. For a relation with
one index `f(x)` and `f[](x)` are the same call. The `fallback` of a call holds at each
of its empty places. The head of a rule and a stream take no empty place.

A rule can ask for a fixed point of its own relation, as in `y[n,m](x) := y[n-1,](x)`.
A round reads an earlier one as a whole, `y[n-1,](x)`, or at a written number,
`y[n-1,0](x)`. For `y[,](x)` Tau refuses a rule that reads an earlier row at the index
that runs inside, as `y[n-1,m](x)` does, also through another relation, and also where no
rule uses that index. In `y[3,](x)` the row is written, and such a rule is fine. Tau also
refuses a call where

* the inner index of a row starts another row of the same relation, as in
  `y[n,m](x) := y[m,](x)`, or
* a head compares the indexes of an outer and an inner round, as `y[n,n](x)` does for
  `y[,](x)`.

A fixpoint call requires the indexes that move with the round to stay
a bounded distance apart. Tau checks the index patterns, ignoring unused
positions. It follows equal arguments passed together through the rules.
For example, a call `g[n,n](x,x)` covered by a head `g[i,i](a,a)` cannot
reach a less specific rule that moves only one index. Passing equal
arguments to the outer fixpoint call alone does not restrict its rounds.
If Tau cannot establish a bound for all the calls it follows, it refuses
the fixpoint call. In that case write the index, as in `r[8]()`.
A call with a `fallback` clause whose indexes are all written is refused, and so is a
fixpoint call of a relation with initial conditions only, or one whose steps need a
call that comes back to itself.

Not all recurrence relations have a fixpoint. The enumeration of the successive
steps may instead enter a loop, and the optional `fallback` clause says what to
return in that case:

```
fp_fallback => "first" | "last" | term | local_spec
```

* `first` returns the value of the first step of the loop,
* `last` returns the value of its last step, after which the first one comes back, and
* any term or formula returns that value verbatim (it must have the same type as
  the recurrence relation).

Each step is a round of the whole relation. Two rounds agree if they give
equivalent answers at every tuple of arguments. The fixpoint, or the first
or last round of a loop, is chosen before its value is read at the arguments
of the call. A constant, a variable, a stream read and a computed argument
all use the same rounds. Even if the value at one tuple stays the same, a
loop elsewhere in the relation makes the fallback apply there too. A call
with explicit indexes still reads the specified step.

When a head repeats a parameter, Tau can compare a round separately
where the arguments are equal and where they differ. Each later test
uses the arguments passed to that call, including any exchanges or
operations on them. Only cases possible in the argument types count.
For instance, three one-bit words cannot all differ. This comparison
also works for sets of programs, without listing the sets. A predicate
can express a choice as a formula. If the selected function value still
needs different terms for different values of a variable and Tau cannot
express it as one term, the call can still be refused.

An uninterpreted constant such as `<:c>` has one value throughout the
rounds. For each assignment to the constants, compare the whole relation
at all arguments. It may settle for some assignments and loop for others.
The fallback applies only where it loops. For example, suppose the only
argument that can change is `x = <:c>:sbf`, and it alternates whenever
`x != 0`. Then even a call at zero takes the fallback for every nonzero
`<:c>`, including every proper nonempty part of `1`. This holds also when
a helper with a repeated parameter tests equality.

The beginning of the loop, and therefore the choices `first` and `last`,
can also depend on the assignment.
For a function whose choice depends on the constants, write a comparison
to use its value. A term alone has no conditional on a formula, so
normalization can leave the call in place.

The loop begins at the first step from which the values go round for ever. With
`g[0](x) := T`, `g[1](x) := F`, `g[2](x) := F` and `g[n](x) := !g[n-1](x)` the steps are
T, F, F, T, F, T, ..., which go round from step 2 on: `first` is `F` and `last` is `T`.

A fallback belongs to its call wherever the call stands, also when the call is the whole
body of a definition, as in `q() := p() fallback T`. It reads as far as it can, so
inside an atom write the call and its fallback in parentheses, `(rotate(x,y,z):sbf
fallback last) = 0`: in `rotate(x,y,z):sbf fallback first = 0` the fallback is the
formula `first = 0`, and the call is refused.

One repeated step is not yet a fixpoint or a loop: the next steps read every
step the rules reach back to, and the values of the other relations they call,
so the enumeration stops only when all of these repeat. For example
`f[0](x) := T`, `f[1](x) := F` and `f[n](x) := f[n-1](x) || !f[n-2](x)` give
T, F, F, T, T, ..., whose fixpoint is T, and `rotate(0,0,1):sbf` above gives 1, 0,
0, 1, ..., a loop. A call in an argument of another, a call with a second
index, and a relation that selects its rule by its arguments called with
other arguments are part of what repeats too: with `p(y) := y = 1`,
`f[n](x) := p(g[n](1,1,1,x))` over a rotation `g` of four arguments gives T,
T, T, x = 1, T, ..., a loop. A call that no rule rewrites past the rules of
fixed indexes, such as one of a relation with no rules, has a value of its own
at each index, which the definitions leave open: when the values of the call
do not depend on it (`f[0](x) := T` and `f[n](x) := f[n-1](x) || u[n](x)`
give T), the enumeration decides as before. Otherwise the rule above for
missing definitions applies. A call a rule makes may have several indexes that
move with the step: with `g[0,m](Y) := Y = 0` and `g[n,m](Y) := !g[m,n-1](Y)`,
`f[n](Y) := g[n,n](Y)` reads `g[n,n-1](Y)`, which reads `g[n-1,n-1](Y)`, and
`normalize f(Y)` gives `Y = 0`. An index merely passed on can be
ignored when every step is covered and no rule uses it. With
`g[n,0](x) := T`, `g[n,m](x) := g[n,m-1](x)` and `h[n](x) := g[n,n](x)`,
`normalize h(0)` gives `T`.

Two rounds of a predicate agree when they give the same condition for
every assignment at every step of every trace. For instance, `[t < 1]`
and `[t < 2]` agree at step 0 and differ at step 1. In contrast,
`[t < 1] && o1[t] = x` and `[t = 0] && o1[0] = x` agree everywhere.
A comparison that needs a missing read follows the same rules as when
written outside the recurrence. Over finite traces this includes reads
past the last step. Over infinite traces a required read before step 0
can leave the formula without a value.

Compare the rounds on all tuples before substituting the arguments of
one call. A read in an argument counts where the selected round uses
that argument. A written fallback reads its own expression. Neither
default fallback reads an argument.

If no `fallback` clause is given, the default is `0` for functions and `F` for
predicates. For example:

```
normalize h(x,y,z,w) fallback last
```

Tau places no limit on the number of rounds it enumerates. The command's
time and memory limits still apply.
The result is a **partial fixed point**. If the requested relation stays
the same throughout the repeat, it is the answer, even if a relation it
calls keeps changing. Otherwise the loop selects the fallback.
The values need no order.

### Known recurrence relation limitations

- **Missing reads in a round.** On infinite traces a comparison that reads
  a step before step 0 is true or false there on its own, at each place
  where it is written. Expanding a connective such as `<->` preserves the
  truth value of each original occurrence. A call at a written index, as
  `q[3]()`, writes its text at the place of the call, so two such calls
  bring two comparisons, also where they are the same call. The rounds
  of a recurrence repeat the comparisons of its rules: with
  `p[n]() := p[n-1]() && o1[t-1] = 0` each round asks for the one that is
  written.
  Where the relation comes to rest for each choice of these truth values,
  or for none, the call has its value. Where it rests for some of them
  only, the choice can decide the specification. Tau refuses it where the
  choice changes its truth on some trace, as outside a recurrence: with
  `p[0]() := T`, `p[1]() := F` and
  `p[n]() := p[n-2]() || o1[t-1] = 0 || [t > 0]`, the odd rounds are T at
  every step if the comparison holds at step 0, and the relation rests at
  T. If it fails there, they are F at step 0 and it never rests. So are
  two bases that hold the same comparison, one each, since these can
  differ at step 0. The message names the read before step 0 and the
  comparisons.
  A clock guard can make a comparison irrelevant at every step that lacks
  the sample. A guard around the fixed point call does not guard the
  comparisons in its rules. Normalizing a call on its own has no first
  step and assumes the samples exist. It can therefore find a fixed point
  where deciding a specification refuses it.

  When a rule passes an earlier sample to an indexed call, as in
  `p[n](x) := p[n-1](o1[t-1])`, each comparison that uses the parameter
  has its own choice while the sample is missing. An unused parameter
  contributes no choice. A read in the arguments of the outer fixed
  point call enters the selected round only after the search.

  Tau expands calls at fixed indices where it can. For copies that
  recursive calls can keep adding, Tau tracks the least and greatest
  truth of each round. If they agree throughout the repeat, those copies
  have no effect. Where two repeating rounds part at both ends, the least
  truth of one above the greatest of the other at some step, the relation
  comes to rest under no choice of the copies, and the fallback holds.
  Ends that merely differ decide nothing, and the message then begins
  "calls bring a comparison with this value of an earlier step".
  On finite traces a comparison decides by itself where a sample is missing,
  also in the rounds. Tau refuses a call if a possibly missing value
  would have to be tested by a repeated parameter in a head, as in
  `h(x, x)`. See [Finite traces (LTLf)](#finite-traces-ltlf).
- **An uninterpreted constant as an index**: with `g[0](x:sbf) := F` and
  `g[n](x:sbf) := T` the call `g[<:c>](0:sbf)` is refused.
- **Comparing values that read calls no rule resolves**: the fixpoint
  enumeration, and the equalities and equivalences the normalizer decides,
  compare two values for every meaning of the calls that no rule resolves
  (such as `g[0](x)` of a recurrence with no base rule). With no quantifier
  or temporal operator in either value, agreement even with an independent
  value for each distinct call suffices. Where no rule fixes the relation
  at particular arguments, Tau also looks for a difference using constant
  functions, projections onto one argument and, for calls without an index,
  loops with the stated `fallback`. If this fails, a call of a
  function is read as a Boolean function of its arguments,
  `g(x) = g(0)x' | g(1)x`, with any values at the corners `g(0)` and `g(1)`.
  That is done when every such call is of a function (not of a
  predicate) of a type with a complement (not `qlt`), with
  arguments of the call's own type that hold no call, and without a
  `fallback`, when the values contain no quantifier and no temporal operator, and when no rule
  fixes the relation at some arguments. Two values that differ so are
  different. Where they agree nothing is decided, since a definition can
  apply an operator or arithmetic to an argument. So with
  `g[n](x):sbf := g[n-1](x)`, `f[0](x):sbf := 0` and
  `f[n](x):sbf := g[n](0) & g[n](1)'`, `normalize f(y:sbf)` gives
  `g[0](0:sbf) g[0](1)'`. When nothing settles it, the command stops with
  the error "the equality could not be decided: the two read calls no rule
  resolves, and no meaning of those calls tried tells them apart" (or "the
  equivalence ..."). The message names the two values and, if the
  comparison at 0 and 1 was inapplicable, says why. The refusal is a
  limit of Tau, not an error in the formula.

## **Constants**

Constants in the Tau Language are elements of some available Boolean algebra,
usually different from just `0` and `1`. Constants in a particular Boolean algebra come
with their own syntax.

A build supports the base types of its pack (see
[Selecting Boolean algebras](#selecting-boolean-algebras--dtau_bas)). The
default pack of a native build has the following, and a WebAssembly build has
no `bv`, `hsb` or `nlang`.  Most are Boolean algebras; `qlt` and `str` are
ω-categorical and decidable, and are supported for that reason:
1. the Boolean algebra of Tau specifications (also referred to as Tau Boolean algebra)
2. the Boolean algebra of simple Boolean functions (`sbf`)
3. the Boolean algebra of bitvectors of fixed bit width (`bv`), with two more readings of
   the same bits as numbers, signed integers (`int`) and floating-point numbers (`float`)
4. the ω-categorical theory of dense linear order without endpoints (`qlt`) — rationals under `<`; ω-categorical and decidable, hence supported
5. the Boolean algebra of rational intervals `[x, y)` (`qint`) — left-closed, right-open; accepts both rational (`1/4`) and decimal (`0.25`) constants
6. the Natural Language Boolean Algebra (`nlang`)
7. the Boolean algebra of lex-half-open polyhedra in ℝ^d (`hsb`) — generalizes `qint` from 1D to d dimensions using canonical halfspaces
8. strings of bytes compared for equality (`str`), the theory of pure equality over infinitely many elements

The Boolean algebra of Tau specifications is an extensional Boolean
algebra that encodes Tau specifications over arbitrary available other Boolean algebras.
As a result, it is possible to have a Tau specification that itself has a Tau specification
as a constant, allowing controlled reasoning of Tau specifications over Tau specifications.

Given the available algebras, the general syntax for constants is the following:

```
constant => "{" (spec | term) "}" [":" base_boolean_algebra_type]
```

where `base_boolean_algebra_type` is given by:

```
base_boolean_algebra_type => "tau" | "sbf" | "bv" '[' bit_width ']'
                           | "int" '[' bit_width ']' | float_type
                           | "qlt" | "qint" | "nlang" | "hsb" | "str"
float_type                => "float" '[' exponent_bits ',' precision ']'
                           | "f16" | "f32" | "f64" | "f128"
```

Note that the bit width of a bitvector type is mandatory: `bv[8]` is a type, while
a bare `bv` is not (a cast `(bv)` takes its width from its atom, see
[Bitvectors](#bitvectors)). Omitting the width is an error: `x:bv = 0` reports
"Incomplete type :bv in x:bv = 0. The type needs a parameter, as in bv[8]." A width is 1 to
65535: `bv[0]` and `bv[65536]` are refused with "a bitvector width is a number
from 1 to 65535". A parameter on a type that takes none, as in `qlt[8]`, is
refused with "... The parameter is not one the type takes." (`sbf[8]` is a type of functions, see [Types](#types).)

As mentioned, we can have a Tau specification seen as a Boolean algebra element (you can omit
the type, since `tau` is the default type). For example, the following is a valid
constant in the Tau Boolean algebra:

```
{ ex x ex y ex z (x & y | z) = 0 } : tau
```

or even a deeper nesting resulting in

```
{ { ex x ex y ex z (x & y | z) = 0 } : tau = 0 } : tau
```

where `x`, `y` and `z` are variables.

Its element is the set of programs that realize the specification, and the
operations of the algebra are those of sets of programs (see
[`tau`](#tau--atomless-boolean-algebra-of-sets-of-programs)).

A constant in the simple Boolean function algebra is for example:

```
{ (x & y | z) } : sbf
```

where `x`, `y` and `z` are variables.

Finally, a constant in the bitvector Boolean algebra follows the syntax:

```
constant => '{' ( "#b" [0-1]+ | "#x" [0-9a-fA-F]+ | [0-9]+ ) '}'
```

The prefix `#x` is written in lower case. The prefixes `0x`/`0X` and
`0b`/`0B` are read like `#x` and `#b`: `{0x1f}:bv[8]` and
`{0b00011111}:bv[8]` are `{ 31 }:bv[8]`. A value must fit in its width:
`{256}:bv[8]` is refused with "the value does not fit in the width
(width=8)". The constants of `int[n]` may have a minus sign, and those of
`float[e,p]` are decimals too (see [Signed integers](#signed-integers) and
[Floating point](#floating-point)).

For example, the following are valid bitvector constants of width 8:

```
{ #x1f } : bv[8]
```
or

```
{ #b00011111 } : bv[8]
```

## **Streams**

Streams represent the input and the output of Tau specifications. They are the
communication with the outside world, so to speak.
We currently have two kinds of them: input streams and output streams.
The syntax is given by

`stream_variable => name "[" (index | variable ("+" | "-") number) ["*"] "]"`

where `name` is a sequence of letters, numbers and `_` starting with a letter, and
`index` is defined in subsection
[Functions and predicates](#functions-and-predicates); `variable "+" number`
reads ahead and `variable "-" number` back. Hence, `o1[t]`, `i1[t]`, `sensor[t]`, `log_out[t-1]` and `o1[t+1]`
are all valid stream variables. A negative position, `o1[-1]`, is refused
outside an update and the text of a `:tau` constant (see
[Pointwise revision details](#pointwise-revision-details)).

A `*` after a fixed position or a shifted index (`o1[3*]`, `o1[t+1*]`,
`o1[t-1*]`, not `o1[t*]`) marks a weak read. It matters only where the read falls
outside the trace: past the end of a finite trace or before step 0. Over finite
traces a plain read makes `=`, `<` and `>` false there and their negations (`!=`, and on a total
order `<=` and `>=`) true, and a starred read the other way round (see
[Finite traces (LTLf)](#finite-traces-ltlf)). On infinite traces a read ahead or
at a fixed step has a value, starred or not.

A starred read before the current step (`o1[t-k*]`) makes its comparison
true at the steps `t < k`, where the step it reads does not exist:
`G(o1[t] = o1[t-1*])` is `G([t < 1] || o1[t] = o1[t-1])`, so `o1[0]` is free
and `o1` keeps its value from there on. With the plain read `o1[t-1]` the
statement depends on a missing sample at step 0, and is refused (see
[Lookback initialization](#lookback-initialization)). When both kinds of
read lack a step, [their order can matter](#reads-before-step-0-and-the-explicit-command).
`!=` is the negation of `=`, so `o1[t] != o1[t-1*]` is false at step 0, as `!(o1[t] = o1[t-1*])`
is, and `G(o1[t] != o1[t-1*])` is `F`. On a total order such as `bv` or `qlt`,
`<=` and `>=` negate `>` and `<`. An interval is its two comparisons, each with
its own reads, and a test of floating-point values (`signbit(o1[t-1*])`) is
true there like `=`. The star decides the whole comparison, so
`o2[t] / o1[t-1*] = 1` is true at step 0 even under `overflow off`. For a
comparison that holds at the steps `t < k`, write them:
`[t < 1] || o1[t] != o1[t-1]`. A formula that `sat`,
`realizable`, `run` or another decision takes over infinite traces reads
the star so, and so does a single rule given as an update (see
[Pointwise revision details](#pointwise-revision-details)), where a starred
fixed step before the update (`o1[-3*]`) is read too.

Elsewhere over infinite traces (a `{ }` constant, a specification with semantic
operators, a definition or a formula stored in the history), `o1[t-k*]`
requires a plain read at least `k` steps back in the same comparison.
A plain read in the same `always` body also suffices if the body contains no
temporal operator and the `always` is outside past operators and definitions.
In these cases the starred read means
`o1[t-k]`: `{ G(o2[t-1] = 1 && o1[t] = o1[t-1*]) }:tau` is
`{ G(o2[t-1] = 1 && o1[t] = o1[t-1]) }:tau`. Any other starred lookback is refused
there, and so is a starred negative position outside an update.

Whether a stream is an input or an output is determined in one of two ways:

1. by an explicit stream definition (`:= in ...` / `:= out ...`, see below), or
2. otherwise by its name: a name starting with a lower-case `i` (or the special
   name `this`) is an input, and a name starting with a lower-case `o` (or the
   special name `u`) is an output.

A stream that is neither declared nor matches one of those naming conventions,
such as `x1` or `O1`, is refused as an undefined I/O stream. This is why the
conventional names `i1`, `i2`, ... and `o1`, `o2`, ... used throughout this
document work without any declaration.

Both kinds of streams are indexed by time starting at the time step 0. A stream
associates to each time step a Boolean algebra element matching the type of the stream.

Which Boolean algebra element is associated, is decided by the Tau specification
in which the stream is used. For example, the specification `G o1[t] = 0`
says that `o1` associates `0` to each time step. One can alternatively think about this
as the value `0` being written into the stream `o1` at each time step.

There are several ways how a stream can refer to a time point. The following list uses an output stream
but input streams can be used in these same ways:
1. `o1[t]` refers to the current time point while executing a specification
2. `o1[t-k]` refers to the time point k steps ago while executing a specification
3. `o1[k]` refers to the fixed time point k while executing a specification
4. `o1[t+k]` refers to the time point k steps ahead; it is rewritten into
   lookbacks when the formula is read (see [Full LTL operators](#full-ltl-operators))

There are currently two ways to assign a type to a stream: either explicitly in a
stream definition (see below) or implicitly, by type inference from the context in
which the stream is used. The inference is performed by the general type system
described in section [Type system](#type-system), so constants, variables and
other streams occurring in the same atomic formula all contribute to the inferred
type. A stream that remains untyped after inference is assigned the default type
`tau`. In the REPL a type given by a declaration of the stream, or by a definition that
reads it, lasts until `reset`: after `o1 : sbf := out console`, `sat always o1[t]:tau = 0`
is refused. A type that a command finds lasts for the commands of its line only: after
`sat always o1[t]:sbf = 0`, a line `sat always o1[t] = 0` reads `o1` as a `tau` stream.

In case a type mismatch is detected, the specification is rejected and execution
does not start.

The syntax of a stream definition is
```
stream_definition => stream_name [":" type] ":=" ("in" | "out") stream
```
where `stream_name` is the name of the stream, `type` is a supported type (`tau`,
`sbf`, `bv[8]`, `int[8]`, `f32`, `qlt`, `qint`, `nlang`, `hsb`, `str`, ..., or a user-defined type — see
[Abstract data types](#abstract-data-types)), `in` marks an input stream and `out`
an output stream, and `stream` is either `console` (meaning that the stream
reads/outputs values from/to the console) or `file(file_name)` which denotes the
file from/into which to read/write (always in double quotes, as in `file("log.tau")`; the first
unescaped `"` ends the file name, so several file stream definitions fit on one line). A file
name takes these escapes: `\"`, `\\`, `\/`, `\a`, `\b`, `\f`, `\n`, `\r`, `\t`, `\v`, a byte as
`\xH` or `\xHH`, and a code point as `\uHHHH` or `\UHHHHHHHH`, where `H` is a hexadecimal
digit. Another character after `\` is a syntax error, so write a Windows path with `/` or
`\\`.

**Row k of an input file is the value of step k**, counted from 0: the first row belongs to step 0, the
next one to step 1, and so on. A step that does not read the stream leaves its row unread, and so does
every step before the first one that reads it, so the files of several streams stay side by side.
With `5`, `6`, `7`, `8` in the rows of `samples.in`, this run gives `o1` the values 0, 0, 7
and 8:
```
i1 : bv[8] := in file("samples.in")
run 4 steps always ([t < 2] ? o1[t]:bv[8] = 0 : o1[t]:bv[8] = i1[t])
```
The same holds for a stream that an update brings in: an update that takes effect at step
5 begins with the sixth row. A step reads a stream only when its value can matter at that
step or at a later one, judged by the values of the steps before it (another input of the
same step does not count), so a file needs rows only up to the last step that reads it, and
those before it must be there also when nothing reads them. The run ends at a step that
reads a stream whose file has no row for it, and names the file and the step. A run at the prompt
without a number of steps still asks `continue? [Enter]/[q]:` there; `q` leaves it. A run refuses an
output on the file of an input.

A list handed over from C++ or Python (`vector_input_stream`) begins at the first step that reads it. From
then on each step has its value, also a step that does not read it, as after an update that takes the
stream out of use for some steps.

A line typed or piped in at the console is not counted that way: it is the value of the step that asks
for it, and a step that asks for nothing takes no line.

The console inputs a step reads are asked one after the other in the order of their
names, compared character by character (`A`, `b`, `i10`, `i2`), not in the order of
their declarations, and an input the step does not read is not asked. So values that
come from a pipe stand in that order, with none for such an input; the run prints each
after the name and the step of the stream that took it.

A run asks for a console value only where the step reads the stream, so a script that writes
one bare line for each input and step is a line off after the first step that reads fewer. A line
can name its stream and step instead, as the run prints them: `i2[0] := {3}`, or with the type,
`i2[0] : bv[3] := {3}`. The `:=` must follow the step or its type.
A `:=` in a comment or inside the value names no input.
The named line gives the value of that read alone, whatever the run asks for when it comes,
in any order and ahead of its step, and it is left unused when the step does not read the stream.
Such a line ends a value above it that is not finished, one that misses a bracket: that value is
refused and asked for again, and the lines after it keep their steps.

After a step that reads no input a run without a number of steps asks whether to go on, unless
all its inputs come from files and one of the next 100 steps reads a row:
Enter goes on, `q` ends the run, and any other line is kept as the value of the next read, in a run
with an input that is typed. A value that waits for its read, with a name or without, is read
although the input has ended, where one of the next hundred steps reads it and the run does not ask
for another one first; a run that ends says what no step has read. A step reads its files before it asks, so a value is not taken by a step for
which a file has no row. The first
steps of a specification that has time constraints, such as `[t < 3]`, and no goal are not asked
about, and `-q` does not end the run there.
A program that uses Tau as a library gives the inputs by name already (`take_step`).

A row that is no value of the stream's type, a blank one before the last value included, ends the
run with an error at its step, and `tau` run on a specification file exits with code 1. No row is
skipped or read as another value, since each belongs to its step. At a terminal the value is asked
for again; from a pipe or a file a bad row stops the run with an error.

For example,
```
i1 : tau := in console
```
or
```
o1 : tau := out console
```
or
```
o2 : tau := out file("log.tau")
```
or, using an arbitrary stream name,
```
sensor : bv[8] := in file("samples.in")
```

A stream definition names a whole stream: a member path in the name, as in
`o.a : sbf := out console`, is refused, in a specification and in the REPL, and
a stream with members is declared with a tuple type instead (see
[Tuple-typed streams](#tuple-typed-streams)).

Stream definitions can be given either as part of a specification's definitions
(each terminated by `.`) or entered directly in the REPL — see subsection
[Functions, predicates and input/output stream variables](#functions-predicates-and-inputoutput-stream-variables).

### Special streams

There are two predefined special `tau` streams called `u` and `this` which are discussed in the beginning of section [pointwise revision](#pointwise-revision)
and subsection [the this input stream](#the-this-input-stream).

## **Variables and uninterpreted constants**

Variables range over Boolean algebra elements. As mentioned in subsection
[Boolean functions](#boolean-functions), each
variable can only appear as part of a `term` and has, thus, a unique type.

The syntax for the non-terminal `variable` depends on whether the `charvar` option
is enabled or not. See [REPL options](#repl-options) for further details about the option. The option is enabled by default.

If `charvar` is enabled, a variable is a single letter other than `T` and `F`, followed by
an arbitrary sequence of numbers.

If `charvar` is disabled, a variable can be any sequence of letters, numbers and `_`,
must however be started by a letter other than `T` and `F`.

The constants of type `sbf` are read the same way: with `charvar` enabled
`{ trade }:sbf` is the product `t & r & a & d & e`, the same element as
`{ rated }:sbf`, and Tau warns about a word of four letters or more there.

With either setting, where a formula can start, a `G`, `H` or `O`
written right before a letter, or before a single `0` or `1`, is read as that operator whenever
the rest is a formula: `Gx = 0` and `G1 = 0` are `G (x = 0)` and
`G (1 = 0)` with `charvar` enabled, `Goo = 0` is `G (oo = 0)` with it
disabled, and `Go1[t] = 0` is `G (o1[t] = 0)` with either. Any other number right behind the
letter belongs to the name: `G2 = x` speaks of the variable `G2`, and `G 2 = x` is `G (2 = x)`.
So it is behind `U`, `S`, `W`, `R` and the operators that are words: `y = z U U2 = x` is
`(y = z) U (U2 = x)`. No variable starts with `F` or `T`.
Between two formulas, an operator with a space on both sides is read before one that touches a
name: `x = 0 W Up(x)` is `(x = 0) W (Up(x))`, and with `charvar` disabled `foo = dataU W baz = 0`
is `(foo = dataU) W (baz = 0)`. Where only one that touches a name fits, it is read:
`x = 0U y = 0` is `(x = 0) U (y = 0)`.
Inside a term the same text is read as variables
are: `x & G1 = 0` reads the variable `G1` with `charvar` enabled, and
`x & Goo = 0` the variable `Goo` with it disabled. A name that a quantifier of the text binds is
that variable everywhere in it: `ex G1 G1 = 0`, and `ex Goo Goo = 0` with `charvar` disabled.
Else start a variable of more than one character with a lower-case letter.

A variable (or stream variable) of a tuple type may additionally be followed
by a member path, as in `l.tag` or `s.line.p.a` — see
[Abstract data types](#abstract-data-types).

In the Tau language a variable can appear free or quantified universally or existentially. Since
a Tau specification has to be a closed formula, in order to be executable, variables appearing
in this context must appear under the scope of a quantifier.
In the Tau REPL, however, you can also work with
open formulas (i.e. when variables are not quantified).
A command that decides or runs a formula refuses free variables and names
all of them together, including functions. This applies to
`sat`, `unsat`, `valid`, `realizable`, `unrealizable`, `unrealizable_core`,
`explain`, `ltl`, `run`, a spec file, `gen` and `compile`. Bind the variable with a
quantifier. For an element one can also write `<:x>` for an uninterpreted constant. In a formula over time
`<:x>` is one value for the whole trace, and `always (ex x ...)` a value for each step.
In front of a temporal operator, `all x always ...` and `ex x sometimes ...` mean the
same as with the quantifier inside (see [Semantics](#semantics)), while `ex x always ...`
and `all x sometimes ...`, one value for all steps, are decided for a type with
finitely many values, such as `bv[2]` (where Tau finds no shorter way it tries every
value), and for any type
where the formula names the value: in `ex x (x != 0 && always o1[t] = x)` it is
the value of `o1`, which keeps it from step 0 on, and in `ex x always o1[t] ^ x = o2[t]`,
or with `+` over numbers whose sums wrap, what `o1` and `o2` leave for it. Where it
names none, the value can still be one that serves every step, or one that a program or
the inputs name at step 0 (see [Known LTL limitations](#known-ltl-limitations) for what
is left).

| Command | Answer |
|---|---|
| `sat x:sbf = 0` | an error: `x` is a free variable |
| `sat ex x x:sbf = 0` | `T` |
| `valid all x x:sbf = 0` | `F` |
| `sat always o1[t]:sbf = <:x>` | `T`, one value for all steps, chosen before step 0 |
| `sat always (ex x o1[t]:sbf = x)` | `T`, a value for each step |
| `sat ex x:bv[2] always o1[t]:bv[2] = x` | `T`, one value for all steps |
| `sat ex x:sbf always o1[t]:sbf = x` | `T`, the formula names the value: it is `o1[0]` |
| `sat ex x:sbf (x != 0 && always o1[t]:sbf = x)` | `T` |
| `sat ex x:sbf always (o1[t]:sbf = x \| i1[t]:sbf)` | `T`, the program chooses `x` at step 0 |
| `sat ex x:sbf always o1[t]:sbf <= x` | `T` |
| `sat all x:sbf sometimes i1[t]:sbf = x` | `F` |

The check reads the formula as written, with the definitions it calls and the text
of its `{ }` constants of type `tau`, so a variable that simplification would drop
still counts. This includes `x` in `x = x` and in `x:bv[2] >> {7} = 0` under
`overflow off`, even though the shift leaves no bits of `x`. On open formulas
`solve` finds values for the free variables. `n`, `qelim` and the other normal forms keep
the remaining elements and functions free.

### Uninterpreted constants

An uninterpreted constant is a symbol of the signature. Only variables
can be bound. `ex <:c>:sbf ...`, `all <:c>:sbf ...` (also `fex` and `fall`)
and a definition head with `<:c>` as a parameter (`p(<:c>) := ...`)
give the error "The constant <:c> cannot be bound by a quantifier"
(or "as a parameter of a definition"). Use a variable instead.
The syntax is mentioned above in subsection [Boolean functions](#boolean-functions).
The names on both sides of the colon together name the constant, so
`<foo:c>` and `<:c>` are two different constants. Neither name is a type:
`<y:sbf>` is the constant named `y:sbf`, typed by its context like
any other term (`<y:sbf> = {1}:bv[8]` makes it a `bv[8]`), and a type, when
given, follows the `>`, as in `<:c>:sbf`.
An uninterpreted constant leaves the specification closed. A named point
`{c}:qlt` is another spelling of `<:c>:qlt` (see the type `qlt` below).

**One signature at each depth.** Outside all blocks the depth is zero.
Entering a `{ S }:tau` block adds one. A name at the same depth denotes one
symbol, in however many blocks it occurs. At another depth it denotes a
different symbol with a type of its own. Count from where a definition is
called or a history entry is inserted, as if its text were written there.

A value `{ S }:tau` is zero exactly when no program realizes `S`. As in a
specification on its own, the program chooses the values of its constants
once, before the first input. This puts no condition on a constant outside
the block. In both questions below, a program can choose 1 for the inner
`<:c>`.

```
tau> sat <:c>:sbf = 0 && { <:c>:sbf != 0 }:tau != 0
%1: T
tau> sat { <:c>:sbf != 0 }:tau = 0
%2: F
```

Think of a member of a program set as a program together with its choice
of constants. Two nonemptiness questions may have different witnesses.
An intersection needs one member that belongs to both sets. Thus
`n { <:c>:sbf = 0 }:tau != 0` gives T, and so does the single question

```
tau> valid { <:c>:sbf = 0 }:tau != 0 && { <:c>:sbf = 1 }:tau != 0 && ({ <:c>:sbf = 0 }:tau & { <:c>:sbf = 1 }:tau) = 0
%1: T
```

No single choice makes the same constant both 0 and 1. Taking the two
complementary cases covers every choice, so
`valid { <:c>:sbf = 0 }:tau | { <:c>:sbf != 0 }:tau = 1` gives T.

At one depth, a type supplied by one block also types the same name in
another block. For a function this includes its arity, and for an operator
its kind, domain and range. The declaration can come from a later block
or from a definition called at that depth. Two types for one symbol are an error. In
`sat <:c>:bv[1] != 0 && { <:c> != 0 && <:c> != 1 }:tau != 0` the outer
bit can be 1. The inner constant defaults to `tau` and can be a nonempty
proper set, so the answer is T. Types are local to the command. Even on
one input line, `sat <:c>:sbf = 0. sat <:c>:bv[1] = 0` uses two types.

An outer constant can itself equal the set described by a block.
`sat <:c>:tau = { <:c>:tau = 0 }:tau` and
`sat <:c>:tau = { G (o1[t]:bv[1] = 0 && <:c>:tau = 0) }:tau` both give T,
as does `sat <:e>:tau = { G (o1[t]:sbf = <:c>:sbf) }:tau`.
In `sat <:c>:tau & { G (o1[t]:tau & <:c>:tau = 0) }:tau != 0` choose
the outer constant to be 1 and the inner constant to be 0.

The same rule applies at every depth. In
`{ o1[0]:tau = { o2[0]:bv[1] = <:b>:bv[1] }:tau }:tau` the value written
to `o1` contains the symbol `<:b>` at depth two. It describes the programs
whose first output on `o2` equals their chosen bit.

The type of the constant makes no difference to the rule. In
`sat { always (o1[t]:qlt > <:c>:qlt && o1[t]:qlt < {2}:qlt) }:tau != 0 && <:c>:qlt >= {2}:qlt`
the inner program can choose 0 and always write 1, while the outer
constant can be 2.

A formula that reads no stream, no time point and no definition, only
constants, has one value at every step: `U`, `R`, `S` and `T` of such
operands are their right operand (`T U (<:c>:qlt = {2}:qlt)` is
`<:c>:qlt = {2}:qlt`), and `φ W ψ` is `φ || ψ`.

A run chooses values for the constants of its own specification, once,
before the first input. The data game keeps each such constant fixed for
the whole play. `realizable` asks whether some choice lets the system win.
For example,
`realizable (G o1[t]:sbf = <:c>) && (F o1[t]:sbf = 0) && (F o1[t]:sbf = 1)`
gives F, since no one value is both 0 and 1. `run` prints its choices
(`<:c> := ...`) and plays the specification with them. A constant inside a
value stays there. In
`run 1 steps (G o1[t]:sbf = 0) && { <:c>:bv[8] != {0}:bv[8] }:tau != 0`
the block has a program with `<:c> = 1`, so the run writes 0 to `o1` and
has no constant of its own to assign.

The run chooses values in the order of the names as it does for outputs
(see [Execution](#execution)). Over `sbf` and `tau`, a constant takes its
type's zero when the conditions allow it, else the least value where there
is one, else the greatest the equations leave.
`<:c>:sbf != 0 && <:c> != {a}:sbf` gives `<:c>:sbf := 1`, and with
`<:c> & {a}:sbf = 0` beside it, `{ a' }:sbf`. If that choice fails, the
run splits off a new part of what the equations leave free and tries
the remainder, then the part alone. Over `tau` it first tries the parts
the constants of the conditions give, since a new one tests a stream of
Tau's own. For example,
`<:c>:sbf != 0 && <:c> != {a}:sbf && <:c> != 1` gives
`<:c> := { x1' }:sbf`. Otherwise it is a value that Tau's solver finds. Which one that
is follows from the conditions as they are written, so it is the same in every run, and
means nothing else.

A `tau` value on a stream keeps its constants, including when a definition
supplies the value or the run prints it. For example, in
`run 1 steps G (o2[t]:tau = { G (o3[t]:sbf = <:c>:sbf) }:tau)`
the output contains `<:c>`. There is no assignment to `<:c>` in the run.
The value `this[t]` gives the running specification with its constant
symbols intact, even after the run has chosen their values.

Inside the logic, `u[t]` and `this[t]` are both values. Their specifications
use the same depth-one symbols. In `u[t] = { G (o2[t]:sbf = <:c>:sbf) }:tau && o1[t]:sbf = <:c>:sbf`
the two written occurrences of `<:c>` are at different depths. Applying
an update is a separate step. Revision takes the specification in `u[t]`
to depth zero, where its `<:c>` now has the type and value of the running
program's `<:c>`. For example, in
`run 3 steps <:c>:sbf = 1 && G (o1[t]:sbf = <:c>:sbf) && G (u[t] = { G (o2[t]:sbf = <:c>:sbf) }:tau)`
the update prints with `<:c>` in it and `o2[1]` is 1.

A block inside the applied update is still a value. In the update
`{ G o3[t]:bv[2] = <:c>:bv[2] }:tau & { G o3[t]:bv[2] = {2} }:tau != 0 && G o2[t]:bv[2] = <:c>:bv[2]`
the intersection is nonempty because its `<:c>` can be 2. That leaves
the `<:c>` read by `o2` unconstrained. When an update introduces a new
constant into a run of the game, the run chooses its value once at revision,
from the values that win the revised game from that step. The run keeps
its earlier choices. An update whose game is lost for every value is
unsatisfiable. If the run cannot perform the revision with the values
already chosen, it leaves the update unapplied.

## **Type system**

### Available types

The default pack of a native build supports the following base types; a
WebAssembly build has no `bv`, `hsb` or `nlang` (see [Constants](#constants)):

1. `tau`: the type of Tau specifications,
2. `sbf`: the type of simple Boolean functions,
3. `bv[n]`: the type of bitvectors of bit width `n`, a number from 1 to
   65535 (another width is refused where it is written); with the same bits,
   `int[n]`, signed integers (see [Signed integers](#signed-integers)), and
   `float[e,p]`, floating-point numbers, `f32` among them (see
   [Floating point](#floating-point)),
4. `qlt`: the ω-categorical theory of the rationals under `<` (dense linear order, no endpoints) — ω-categorical and decidable, hence supported,
5. `qint`: the Boolean algebra of left-closed, right-open rational intervals `[x, y)`; accepts both rational (`1/4`) and decimal (`0.25`) endpoint constants,
6. `nlang`: the Natural Language Boolean Algebra (its oracle needs an API key: `nlang-api-key`, `TAU_NLANG_API_KEY`, or `OPENAI_API_KEY` / `ANTHROPIC_API_KEY`, see [nlang](#nlang--natural-language-boolean-algebra-experimental)),
7. `hsb`: the Boolean algebra of lex-half-open polyhedra in ℝ^d — generalizes `qint` from 1D to d dimensions using canonical halfspaces (see [hsb](#hsb--lex-half-open-polyhedra)), and
8. `str`: strings of bytes, compared with `=` and `!=` only (see [str](#str--strings-compared-for-equality)).

Variables bound by `ex` and `all`, and the unknowns of `solve`, can also be Boolean functions over one of the
Boolean algebras among these, with a type such as `bf<bv[8]>[2->1]` or `sbf[2]`; see
section [Quantifiers over Boolean functions](#quantifiers-over-boolean-functions). Variables bound by `ex` and `all` can be operators from one
Boolean algebra to another as well, `hemi<bv[4],sbf>`; see section
[Operators between Boolean algebras](#operators-between-boolean-algebras).

In addition, user-defined type names — aliases of base types and tuple
types — can be introduced with a `type` definition; see section
[Abstract data types](#abstract-data-types).

You can type the following elements: variables, streams, recurrence relations,
constants and (term) constants. In order to do so, you just add the type
information after a colon `:`. For example,

```
x : sbf
o1[t] : bv[8]
{ #b00001111 } : bv[16]
{ ex x ex y (x & y) = 0 } : tau
1: tau
```

are all valid typed elements.

Write a function's result type after the head.

```
f(x) : tau := ...
g[n](x, y) : sbf := ...
```

Write a parameter's type next to its name.

```
p(x : tau) := ...
q[n](x : sbf, y : tau) := ...
```

An element with no type information defaults to `tau`. A function
variable has no default algebra (see [Types](#types)).

#### The type of a definition

A definition has one signature. A predicate has a type for each parameter.
A function also has a result type. Under `overflow off` its
parameters and result can have different widths. The rules of a recurrence are one definition, so a type
that one of them writes holds for the others: after `p[0](x:sbf) := x = 0` the rule
`p[n](x) := p[n-1](x)` has an `x` of type `sbf`. Two rules that write two types, as
`d[n,0](f:sbf[1])` and `d[n,1](x:sbf)`, are refused with an error that names both. What the
text leaves open the definition takes from its calls. This holds across `overflow` and
`rounding` directives and inside `{ }:tau` constants that use the same definition.
Inside such a value, a parameter types a bare `0` or `1` as it does outside.
The value can also use aliases and tuple types declared in the session.
This holds at every depth and for values supplied to a stream of type `tau`.

Each rule keeps the arithmetic in force where it was defined. For
example, enter `p[n](x) := x + x = 0`, then `overflow off`. Now
`sat p[0](x) := x = 0. { p[0](0:bv[2]) && p[1]({2}:bv[2]) }:tau != 0`
gives `T`. The sum at index 1 still wraps to 0 in two bits.

If a replacement changes a function's result type, define each stored caller
that used the old result type again before using that caller.
After `foo(x, y) := x`, `solve x:sbf = foo(1, 0)` gives `foo` the type `sbf`. A variable that
the body binds and compares with a parameter takes its type with it: after
`p(x) := ex y y = x'`, `valid all a:sbf p(a)` gives `sbf` to `x` and to `y`. Two calls at
two types are refused, in one command and in two, with an error that names both:
`valid all b:bv[4] foo(b, 0) = b` is a type error from then on. The type goes on to what
the definition calls. After `h(x) := x'` and `g(x) := h(x)`, `valid all a:sbf g(a) = a'`
gives `sbf` to `g` and to `h`. When the default `tau` applies, the definition keeps it too.

Under `overflow off` a sum, product, `min`, `max` or cast in a function
can give the result a width of its own. Each parameter can then take
its type from the body or a call. A parameter still untyped takes the
common type of the other parameters if they have one. If none has a
type, it takes the result type when known.

| Command under `overflow off` | Answer |
|---|---|
| `sat f(x) := x + x. f({200}:bv[8]) = {400}:bv[9]` | `T` |
| `sat f(x:bv[8], y) := min(x, y). f({3}, {5}:bv[4]) = {3}:bv[8]` | `T` |
| `sat f(x, y) := min(x, y). f({3}, {5}) = {3}:bv[8]` | `T` |

In the first row `x` has eight bits and the sum has nine. In the
second `y` has four bits. In the third both parameters take eight
bits from the result.

A definition entered as a command of its own keeps open what its text
leaves open. The first command that uses it gives these types, also
through another definition and inside a value of type `tau`. Only then
does a parameter still without a type take the common type of the
others. For example, enter `f(x:bv[8], y) := min(x, y)` on a line of
its own. Then `sat f({3}, {5}:bv[4]) = {3}:bv[8]` gives `T` and
`y` has four bits.

`defs` shows the type that a definition has taken. A definition that is written anew starts
without one, and a command that is refused gives none. A rule of a recurrence that is
written anew beside another one, as `w[n]` beside `w[0]`, takes the type that `w` has. The
same holds for the definitions registered through the API.

A tuple supplies one argument per member. With
`type P = {a:sbf, b:bv[4]}` and `q(x, y) := x = 0 && y = 0`, `sat ex p:P q(p)` and
`sat ex a:sbf ex b:bv[4] q(a, b)` ask the same.

A predicate parameter can type a literal such as `0` or `1`. A variable passed
as an argument needs its own type or one from its context. Otherwise it takes
the default type `tau`. After `p(x : sbf) := x = 0`, `p(a)` is refused
with "the call disagrees with the argument types of its definition", while
`p(a:sbf)` and `p(a) && a = {x}:sbf` are accepted. In a definition a term over a
parameter without a type waits for the type that a command gives: `r(x) := p(x')` is
accepted, and `valid all a:sbf (r(a) <-> a = 1)` is `T`. An indexed call of a function,
`g[1](a, b)`, takes the type of the function, and a fixpoint call takes the type
written on it (see [Functions and predicates](#functions-and-predicates)). One without
arguments, `v()` after `v[0]():sbf := 0` and `v[n]():sbf := v[n-1]() | {a}:sbf`, holds
no name whose type could be open, and takes the type of the function as well.

#### `tau` — atomless Boolean algebra of sets of programs

An untyped Boolean term has type `tau` (see [Constants](#constants)).
A value `{ S }:tau` is the set of programs that realize `S`. Inside the
braces write a specification, including `-`, `&&&` and `|||` at its
top level. Between values use `'`, `&`, `|` and `^`. See
[Program-level combination of specifications](#program-level-combination-of-specifications)
for the operations and comparisons.

```
{ always o1[t]:sbf = i1[t]:sbf }:tau     # the programs that copy i1 to o1
{ T }:tau                                # every program (1)
{ F }:tau                                # no program (0)
{ always o1[t]:sbf = 0 }:tau | { always o1[t]:sbf = 1 }:tau
                                         # { (always o1[t]:sbf = 0) ||| (always o1[t]:sbf = 1) }:tau
{ always i1[t]:bv[1] = 0 }:tau'          # every program: none keeps an input at 0
```

Deciding equality can take a synthesis game. For a value passed to
`u`, see [Comparing updates](#comparing-updates). A value printed by
`solve` or `run` can name a new output `o__split<n>`. See
[Atomlessness and split streams](#atomlessness-and-split-streams).

#### `qlt` — ω-categorical dense linear order

`qlt` represents the first-order theory of the rationals under `<`: a dense
linear order without endpoints.  This theory is ω-categorical, decidable, and
admits quantifier elimination, which is why tau-lang supports it.  `qlt` is
not a Boolean algebra: its quantifiers are decided by qlt's own elimination
(`qlt_omcat_qe`), not by the Boolean-algebra pipeline.

A `qlt` value is one rational number.  A constant is a rational, for
example `{1/2}:qlt`, or a name in braces.  A number, and a quotient of two,
needs no braces: `x:qlt < 1/2`, `x = 5` and `x = 0.45`, and here `0` and `1` are
the rationals 0 and 1. Write negative numbers and numbers with an exponent
in braces. Under `overflow off` a quotient needs braces too.

```
{ 1/3 }:qlt            # the rational 1/3
{ 0.45 }:qlt           # a decimal: the rational 9/20
{ 2e-3 }:qlt           # an exponent: the rational 1/500
{ c }:qlt              # a named point: the constant <:c>:qlt, one rational
0, 1                   # in a qlt term, the rationals 0 and 1
```

Constants are exact rationals.  Rational (`p/q`), decimal (`0.d…`) and
exponent (`2e-3`) literals are accepted, and a numerator or denominator may
have any number of digits: `{1/3}`, `{0.000000000000000000000000000001}` and
`{123456789012345678901234567890}` are exact. A decimal exponent expands to
a power of ten. Large exponents can exhaust time or memory. Set command
limits before using large values. A bare `0` or `1` in a `qlt` term is the rational, the same
value as `{0}:qlt` and `{1}:qlt`: `x:qlt != 0` says that `x` is not zero.

An interval, a union, `top`, `bot` and the infinities (`inf`, `infinity`, with
or without a sign, and `minf`) are sets or ends, not rationals, and are refused
under `:qlt`; a constant of such a name is written `<:infinity>:qlt`:

```
tau> n {[0,1)}:qlt = x:qlt
A qlt constant holds one rational. Use qint for sets of [a,b) intervals, or compare the point with the endpoints.
```

`top`, `bot` and `bottom` name the greatest and the least element of a Boolean
algebra, and `qlt` is not one: `{top}:qlt`, an interval with one of them as an
end, and a union with one of them are refused with "A qlt constant holds one
rational. The type qlt is not a Boolean algebra, so it has no top and no
bottom. Use qint for sets of rationals, where top is all of them and bot is
none."

A set of rationals made of half-open intervals `[a,b)` and rays is a value of
`qint`.  Membership of a `qlt` point in a set is written as comparisons with
the endpoints: `x` in `[0,1)` is `{0}:qlt <= x && x < {1}:qlt`, and `x` in
`(0,1) | [3,5)` is `({0}:qlt < x && x < {1}:qlt) || ({3}:qlt <= x && x < {5}:qlt)`.
No operation combines a `qlt` term with a `qint` term.

What applies to `qlt` terms: `=`, `!=`, `<`, `<=`, `>`, `>=` (and the
negated `!<` and so on), quantifiers over `qlt` variables, and the formula
connectives.  `&`, `|`, `'`, `^`, juxtaposition, `fex` and `fall` are type errors:

```
tau> n x:qlt & y = {0}:qlt
The type :qlt is not a Boolean algebra: its values are points, and &, |, ', ^, fex and fall do not apply to them. Compare points with =, !=, <, <=, > and >=. (value=xy)
```

The order is total and has no ends: `all x:qlt (x > {1}:qlt || x <= {1}:qlt)`
is `T`, `ex x:qlt all y:qlt (y <= x)` is `F`, and
`all x:qlt ex y:qlt (x < y)` is `T`.

A quantifier over a `qlt` variable is decided by cells: the constants cut
the rationals into the constants themselves, the open gaps between them and
the two rays beyond them, and every point of one cell satisfies the same
atoms.  One point per cell therefore decides `ex` (some cell satisfies the
body) and `all` (every cell does), exactly.  So
`ex x:qlt (x = {3}:qlt && x = {5}:qlt)` is `F` and
`all x:qlt (({0}:qlt < x && x < {1}:qlt) -> x < {1}:qlt)` is `T`.  An order
atom between two variables is eliminated by the dense-order rules
(`ex x (a < x && x < b)` is `a < b`).  With one other free variable `y` the
result is a formula over `y`, the comparisons of `y` with the ends of the
cells where the body holds: `ex x:qlt (x > y:qlt && x <= {1}:qlt)` is
`y < { 1 }:qlt`.  When none of these applies the binder stays.  A decision by
cells has no cap on the instances it evaluates or on the free variables and
names it ranges over: the cells are finitely many, so the decision ends by
itself, and only the `time-limit` and `memory-limit` of the command stop it
earlier.  `qlt-cells-budget` and `qlt-cells-max-params` are retired: they
stay settable, so scripts that set them still run, but change nothing.

`solve`, `run` and a program of `tau compile` give every `qlt` variable or
output one rational: qlt's own solver picks the values, preferring simple
ones, and `solve` answers `no solution` when no points satisfy the system
(`solve x:qlt <= {0}:qlt || x >= {1}:qlt` gives `x := { 2 }:qlt`;
`solve x:qlt = {0}:qlt && x = {1}:qlt` has no solution).  An atom the solver
does not read is an internal error that names it, never `no solution` and
never `UNKNOWN`.  A function symbol
without a definition is an error, as for `sat`.  Values have
no size limit: `solve x:qlt > {9223372036854775807}:qlt` gives
`x := { 9223372036854775808 }:qlt`, and a `run` whose strategy keeps halving
a gap goes on as long as it is asked to.  With one qlt variable, `--min`
and `--max` give the least or greatest solution when one exists
(`solve --min ({7/4}:qlt <= x:qlt)` gives `x := { 7/4 }:qlt`) and say that
none exists when the solutions have an open bound or none
(`solve --min (x:qlt < {-2}:qlt)`). With several qlt variables the order
of solutions is lexicographic, the variables taken in the order of
their first appearance in the formula as written: the first variable least
(greatest), then the next one with the first fixed, and so on.
`solve --min ((x:qlt = {0}:qlt && y:qlt = {1}:qlt) || (x = {1}:qlt && y = {0}:qlt))`
gives `x := { 0 }:qlt` and `y := { 1 }:qlt`; the same formula written with
`y` first gives `x := { 1 }:qlt` and `y := { 0 }:qlt`. Such an extreme may
not exist although every variable is bounded: the answer then names the
variable that has none (`solve --min ({0}:qlt < x:qlt && x <= {1}:qlt &&
{0}:qlt <= y:qlt && y <= {1}:qlt)`: x has no least value).
They answer for the variables as written: a qlt variable that nothing
constrains (`solve --min (x:qlt <= x)`) ranges over all rationals, so no
extreme exists. A named point is a constant whose value is part of the
solution, so it is one of the variables, in the order of its first
appearance: `solve --max ({c}:qlt <= x:qlt && x <= {3}:qlt)` gives
`x := { 3 }:qlt` and `<:c>:qlt := { 3 }:qlt`, and
`solve --min ({c}:qlt <= x:qlt && {2}:qlt <= x)` has no minimum, since c
has no least value.
When the free variables have different types, solutions use the product order.
A least solution must attain the least value of every coordinate at once.
A greatest solution must attain every greatest value. For example,
`solve --min ((x:qlt >= {0}:qlt && b:sbf = 0) || (x >= {1}:qlt && b = 1))`
gives `x := { 0 }:qlt` and `b := { 0 }:sbf`. If the only solutions are
`(0, 1)` and `(1, 0)`, Tau reports that there is no least or greatest solution.
Beside a variable of another type, several variables of one type also follow
the product order: `solve --max (x:bv[4] + y:bv[4] = {5}:bv[4] && b:sbf = 0)`
has no greatest solution, since `(14, 7)` is not below `(15, 6)`, while
without `b` the answer is `x := { 15 }:bv[4]`, `y := { 6 }:bv[4]`.
Values that an atom relates across types, as a cast relates two widths of
bitvectors, are solved together and follow the same order:
`solve --max ((bv[8]) x:bv[4] = y:bv[8])` gives `x := { 15 }:bv[4]` and `y := { 15 }:bv[8]`.
A formula that folds to `T` constrains no variable, in any type: plain `solve`
prints an empty solution block, and every value is a solution. With `--min`
or `--max`, a variable of a Boolean algebra or a bitvector type that the
simplified formula does not constrain takes the least or greatest value of its type:
`solve --max (b:sbf = b)` gives `b := { 1 }:sbf`.
`always o1[t]:qlt != o2[t]:qlt` runs with `o1[0] := 0`, `o2[0] := 1`.  When no
strategy exists, `run` refuses the specification: as unrealizable when the
game decides it, and with `Tau specification is unsat` when its `always` part
alone does, as for `always i1[t]:qlt < {1}:qlt`.

A named constant `{c}:qlt` is the uninterpreted constant `<:c>:qlt` (see
[Uninterpreted constants](#uninterpreted-constants)): one rational, a
constant symbol at its depth, printed `<:c>:qlt`
(a name that starts with `_`, which `<...>` does not take, prints as
`{ _x }:qlt`).
The two spellings name one constant, and two names may be the same
rational.  `sat`, `solve`, `run` and `realizable` ask whether some value
serves: `sat {c}:qlt < {0}:qlt` is `T` and `valid {c}:qlt < {0}:qlt` is
`F`; `solve x:qlt > {c}:qlt` gives `x := { 1 }:qlt` and
`<:c>:qlt := { 0 }:qlt`; `solve x:qlt = {c}:qlt && x != <:c>:qlt` has no
solution; and `run` chooses the value once, before the first step.
Normalization decides what holds for every value and keeps what holds for
some values only, so `{c}:qlt = {c}:qlt` is `T` and
`ex x:qlt (x = {c}:qlt)` is `T`, while `{c}:qlt != {0}:qlt` and
`{c}:qlt = {d}:qlt` stay as they are.  A result that depends on the value
is a formula over the constant: `ex x:qlt (x > y:qlt && x < {c}:qlt)` is
`y < <:c>:qlt`.  `{c}:qlt < {d}:qlt || {d}:qlt <= {c}:qlt` is `T`, while
`{c}:qlt < {d}:qlt` stays.

A run reads a named point the same way.  The input `c` (or `{c}:qlt`) of
a `qlt` stream is the value the run has chosen for `<:c>:qlt`: with
`G (o1[t]:qlt = i1[t]:qlt && <:c>:qlt = {3}:qlt)` it is 3, and the run
writes `o1[0] := 3`.  The run chooses nothing for such an input.  An
input that names a point the run cannot read is refused, and the input
is asked for again: a name the run has as a constant of another type
(at depth zero), a name of the specification that
normalization folded away, which the run has no value for, and a name
the run has no constant of.
An `output-prefer` value is read the same way: `--output-prefer o1=c`
prefers the run's value of `<:c>:qlt`.  A preference that names a point
the run cannot read is dropped, with a warning the first time, and the
step goes on without it; it reads the point once the run has a value for
it, for example after an update that gives one.

#### `str` — strings compared for equality

A `str` value is a string of bytes, and `=` and `!=` are the only things to ask of
it: names, keys, prompts and replies that a program keeps, passes on and compares.

```
{ "yes" }:str               # the text between the quotes
{ "" }:str                  # the empty string
{ "say ""no""" }:str        # a quote inside is written twice: say "no"
{ "C:\new }" }:str          # every other character is itself, a backslash and a brace too
{ #x00ff }:str              # any bytes, two hexadecimal digits each
<:key>:str                  # a constant whose value is open
```

A text is UTF-8 without control characters (U+0000 to U+001F and U+007F to U+009F); a
string with a line break or with bytes that are no text is written in hexadecimal. Tau
prints a value the same way, as text when it is text and by its bytes otherwise, so what
it prints reads back as the same value. Two strings are equal when their bytes are; two
spellings of one accented letter differ. A word without quotes is refused, since it
could mean two things:

```
tau> sat { yes }:str = <:a>:str
a string is written in quotes: write { "yes" }:str for the text, or <:yes>:str for a name whose value is open
```

There are infinitely many strings, so there is always one more:
`all x:str ex y:str (y != x && y != { "a" }:str)` is `T` and `ex x:str all y:str (x = y)`
is `F`. Quantifiers are eliminated exactly, and `realizable` is decided with strings
kept from step to step.

What does not apply to strings is a type error: `&`, `|`, `'`, `^`, `fex`, `fall`, a bare
`0` or `1`, and the order comparisons, so `solve` takes no `--min` or `--max` either.
Nothing looks inside a string: no length, no concatenation, no "begins with". With
concatenation, or with strings compared by length or by how they begin, it could no longer be
decided whether a program exists ([why](docs/design/strings.md#why-equality-only)). An
ordinary function outside computes such a thing and hands the answer in on a `bv[1]` stream.

Where a string is left open, a program or `solve` makes one up, the first it may take of the
empty string, `#x00`, `#x01`, ... So `solve x:str != y:str` gives `x := { "" }:str` and
`y := { #x00 }:str`, and an output that nothing constrains is empty. Such a string is
predictable; it is no password. Which one an output gets follows from its own rules and those
of the outputs that a rule ties to it: a rule about another output changes nothing, also where
both read the same input.

Where an output must repeat one of several strings, the program takes the first it may take
of: a literal, an input of this step, an earlier value, another output of this step. Of two
literals the shorter comes first, of two streams the one with the shorter name, then the
alphabet: `always (o1[t]:str = i1[t]:str || o1[t]:str = i2[t]:str)` gives `i1`, whichever text
is shorter. If it matters which one is taken, say it in the specification
([the rule](docs/design/strings.md#which-string-a-program-gives)).

On a stream a string is typed with its quotes, or by its bytes as `#x00ff`, one to a line and
without the braces and the type. It is printed the same way. The empty string is a string
like any other, so a program that has nothing to say at a step says so on a `bv[1]` output
beside the text, as `shown` does in `examples/ask_check_again`. For example:

```
tau> run always (o1[t]:str = i1[t]:str)
i1[0] : str := "hello"
o1[0] := "hello"
```

The Python module takes a `str` or `bytes` for an input of this type as the string
itself, quotes and all, so a text from outside is never read as Tau syntax. `str(v)` of an
output `v` is the string, `bytes(v)` its bytes when they need not be text, and `v.text` the
literal as Tau writes it.

`examples/ask_check_again` is a program over strings that decides what to prompt: it asks a
language model, has the reply checked, asks again with the reply that failed, and gives up
after three tries. `check.py` there asks Tau for what must be true of it whatever the model
answers, for example: a reply that the checker did not pass is never shown, only an apology.
`host.py` runs it with a stand-in for the model.

#### `qint` — atomless Boolean algebra of rational intervals

`qint` represents the atomless Boolean algebra of left-closed, right-open
intervals `[a, b)` over the rationals on the extended real line.  Elements
are finite unions of such intervals.  The sentinels `-inf` and `+inf` are
supported as endpoints, also written `-infinity`, `inf`, `infinity` and
`+infinity`.  `top` is the whole line, and `bot` (or `bottom`) the empty set.

Every endpoint is an exact rational of any size, so `1/3` and
`0.3333333333333333` are different endpoints, and every nonempty element
has a nonempty proper part.  Rational (`1/4`), decimal (`0.25`, `2e-3`)
and integer endpoint syntaxes are accepted, plus `-inf`/`+inf`. Exponents
have the same limits as for `qlt`. An endpoint prints as an integer,
a terminating decimal or `p/q`.  Inside `{...}:qint`, a bare `0` and `1`
are the algebraic bottom and top; any other bare number is rejected, because
`qint` has no points -- write an interval such as `[n, n+1)` instead.

Elements are written as interval expressions inside `{...}:qint`:

```
{ [0,1) }:qint           # unit interval [0, 1)
{ [1/2,+inf) }:qint      # from 1/2 to +infinity (rational syntax)
{ [0.5,+inf) }:qint      # identical to above (decimal syntax)
{ [-inf,0) }:qint        # everything strictly negative
{ [0,1/2) | [1,2) }:qint # union of two intervals
```

Each piece is a left-closed, right-open interval, and every Boolean
combination is again a finite union of such intervals. `qint` is atomless:
it has no atoms and no points, so a single point cannot be written.

#### `hsb` — lex-half-open polyhedra

`hsb` represents the atomless Boolean algebra of *lex-half-open polyhedra* in
ℝ^d (LP_d^Q).  It generalizes `qint` from 1D to d dimensions using canonical
halfspaces.

**Mathematical construction.** For a normal vector w ∈ ℝ^d \ {0}, define:
- L(w) = min{i : w_i ≠ 0} — the lex-leading index
- s(w) = sign(w_{L(w)}) ∈ {+1, −1} — the lex-leading sign

The canonical halfspace H_{w,b} is:
- `{ x : ⟨w,x⟩ + b ≤ 0 }` if s(w) = −1 (closed — boundary included)
- `{ x : ⟨w,x⟩ + b < 0 }` if s(w) = +1 (open — boundary excluded)

**Key properties:**
1. **Complement**: ℝ^d \ H_{w,b} = H_{−w,−b}.  Negating the normal flips the
   lex-leading sign, hence flips open↔closed.
2. **No equalities**: for any v ≠ 0, exactly one of {⟨v,x⟩ ≤ c} and
   {⟨v,x⟩ ≥ c} is canonical, so {⟨v,x⟩ = c} is never expressible.
3. **Atomless**: every non-empty element has non-empty interior (because no
   equalities → full-dimensional cells), so it has a non-empty proper part.
4. **1D reduction**: when d = 1, H_{w,b} gives exactly the half-open intervals
   `[a, b)` of `qint`.

Elements are formula trees of canonical halfspaces combined with Boolean
operations (&, |, ~).  Emptiness checking asks cvc5 (QF_LRA) once, with the
tree as it stands, whether the element has a point.  The halfspace coefficients
and biases are exact rationals of unbounded size: a literal is read without
rounding (`0.1 + 0.2` is exactly `0.3`), cvc5 receives each value as its exact
fraction, and an element prints each value exactly, as an integer, as a
decimal when its expansion terminates (`0.3`), and as a fraction otherwise
(`1/3`), so the printed text parses back to the same element.

`hsb` is in the default pack of every native build; a WebAssembly build has
none, since cvc5 links GMP.

Nothing caps an `hsb` constant. The dimension of a literal is not capped: `x[i]`
reads for any index that fits in 64 bits. A half-space is a vector of `i + 1`
exact rationals, so a very high index is a large vector, and when the vector
does not fit what the `memory-limit` leaves the command, the command ends with
"memory limit reached" before the vector is allocated, whether or not a limit
is open on the line. With no memory limit, an index whose vector is more than a
vector can hold or than the machine has memory is refused as too large to
allocate; any other is allocated as asked. The cells of a normal form and the products a
split goes through are not capped either: the splitting ends by itself, on the finitely many
boundaries the constant reads, and only the `time-limit` and `memory-limit` of
the command stop it earlier. The options `hsb-max-dimension` (a parse error
past 4096) and `hsb-max-dnf-clauses` (UNKNOWN past 1048576 cells), which used
to cap them, are retired: they stay settable (`--hsb-max-dimension`, `set
hsb-max-dnf-clauses`, `TAU_HSB_MAX_DIMENSION`) but have no effect.

**Constants.** A constant is written as:

| Input | Meaning |
|-------|---------|
| `top` | Universe (ℝ^d) |
| `bot`, `bottom` | Empty set |
| `x[0] < 0` | Single open halfspace (x[0] < 0) |
| `0 <= x[0]` | Single closed halfspace (x[0] >= 0): read as `-x[0] <= 0` |
| `x[0] < 1` | Constant bound: read as `x[0] - 1 < 0` |
| `x[1] <= x[0]` | Variable bound (x[0] >= x[1]): read as `-x[0] + x[1] <= 0` |
| `x[0]*0.5 + 0.7 < 0` | Halfspace with coefficient and bias |
| `0.5*x[0] + -0.3*x[1] + 0.7 < 0` | Multivariate halfspace |
| `2*x[0] < x[1] - 1` | Linear expressions on both sides: read as `2*x[0] - x[1] + 1 < 0` |
| `(x[0] < 0 & x[1] < 0)` | Conjunction of halfspaces (parentheses required) |
| `((x[0] < 0 & x[1] < 0) \| ~(x[2] < 0))` | Disjunction and negation |

Coefficients can appear before (`0.5*x[0]`) or after (`x[0]*0.5`) the variable.
Both sides of a half-space are linear expressions (`linexpr < linexpr` or
`linexpr <= linexpr`); the parser moves the right-hand side to the left, so
`x[0] < 1` is `x[0] - 1 < 0`, `x[1] <= x[0]` is `-x[0] + x[1] <= 0`, and
`x[0] + x[1] < x[1] + 3` is `x[0] - 3 < 0`. A comparison whose variables all
cancel (`x[0] < x[0]`, `1 < 2`) is rejected. Coefficients and biases are
unsigned numbers written as integers, decimals (`0.5`) or fractions (`1/2`);
a leading `-` negates a term, and a fraction with a zero denominator is
rejected.

**Strictness is canonical, not chosen by the operator.** The algebra is the
Boolean algebra of *lex-half-open* polyhedra: for a normal vector `w` whose
first non-zero coefficient is positive the algebra contains only the open
half-space `⟨w,x⟩ + b < 0`, and for a negative leading coefficient only the
closed one `⟨w,x⟩ + b <= 0`; the complement of an element flips both the
sign and the strictness, which is what keeps the family closed under the
Boolean operations. So `x[0] < 1` (open, x[0] < 1) and `1 <= x[0]` (closed,
x[0] >= 1) are elements, while the closed set x[0] <= 1 and the open set
x[0] > 1 are not. A literal whose operator names one of the two missing
sets (`x[0] <= 1`, `1 < x[0]`) is rejected with an error that shows the
element the algebra does have (`x[0] - 1 < 0`, `-x[0] + 1 <= 0`); put the
leading variable on the other side of the comparison to name the other
bound. The printed form of an element always shows its canonical operator.
Inside `{...}:hsb`, `&`, `|` and `~` combine constraints; every `&`/`|`
combination must be parenthesised.  The same combinations are also available
through the Boolean algebra operations at the formula level.


#### `nlang` — Natural Language Boolean Algebra (experimental)

> **Warning: `nlang` is defunct.**  Do not rely on it.  Its answers come from
> an external LLM oracle and are not reproducible.  A command that uses an `nlang` constant or type prints a warning
> saying so, the help text of each `nlang-*` option starts with `defunct:`,
> and a self-check that cannot run for want of `nlang-api-key` says so too.
> The rest of this section describes it as it stands.

> **Note:** `nlang` is experimental.  Its semantics depend on an external LLM
> oracle and results may be non-deterministic or inconsistent across
> API calls.  Use for exploration and prototyping only.

`nlang` represents a Boolean algebra whose elements are natural language concept
descriptions (strings).  Boolean operations compose descriptions using English
connectives:

- `{ A }:nlang | { B }:nlang` produces `"(A) or (B)"`
- `{ A }:nlang & { B }:nlang` produces `"(A) and (B)"`
- `{ A }:nlang'` produces `"not (A)"`

An LLM endpoint serves as the semantic oracle for equality, emptiness, and
universality tests. Two providers are supported: `openai`, any
OpenAI-compatible chat completions endpoint (`<endpoint>/chat/completions`),
and `anthropic`, the Anthropic Messages API (`<endpoint>/messages`).

Every setting is an option of `nlang`, with the same name on each surface:
the command line (`--nlang-model claude-opus-5-5`), the REPL
(`set nlang-model claude-opus-5-5`, `get nlang-model`), the options
repository of the C++ API (`idni::options().set_text("nlang-model", ...)`)
and the Python bindings (`set_option("nlang-model", ...)`); a WebAssembly
build, the JavaScript binding among them, has no `nlang`. An option takes its
environment variable at start, and an empty text option takes its default:

| option               | kind  | environment              | default |
|----------------------|-------|--------------------------|---------|
| `nlang-provider`     | text  | `TAU_NLANG_PROVIDER`     | detected, else `openai` |
| `nlang-endpoint`     | text  | `TAU_NLANG_ENDPOINT`     | `https://api.openai.com/v1` or `https://api.anthropic.com/v1` |
| `nlang-model`        | text  | `TAU_NLANG_MODEL`        | `openai`: none, the endpoint picks its own; `anthropic`: `claude-opus-5-5` |
| `nlang-api-key`      | text  | `TAU_NLANG_API_KEY`      | `OPENAI_API_KEY` or `ANTHROPIC_API_KEY` by provider, for the provider's own endpoint only |
| `nlang-effort`       | text  | `TAU_NLANG_EFFORT`       | `low` for the default `anthropic` model, none otherwise |
| `nlang-max-tokens`   | count | `TAU_NLANG_MAX_TOKENS`   | 16000 (0 = the default) |
| `nlang-http-timeout` | count | `TAU_NLANG_HTTP_TIMEOUT` | 0 = no cap |
| `nlang-cache-max`    | count | `TAU_NLANG_CACHE_MAX`    | 65536 answers per cache, a full one is emptied (0 = no cap) |
| `nlang-fallback`     | flag  | `TAU_NLANG_FALLBACK`     | on |

- **Provider detection.** When `nlang-provider` is empty, the provider is
  `anthropic` when the text of the endpoint contains `anthropic`, or when no
  endpoint is given and `ANTHROPIC_API_KEY` is the only provider key;
  otherwise it is `openai`. A value other than `openai` or `anthropic` is an
  error, also in the variable.
- **Where the key goes.** `nlang-endpoint` takes an `https` URL, or an
  `http` one to this machine (`localhost`, `127.x.x.x` or `[::1]`); any
  other is an error, also in the variable. The provider's own
  `OPENAI_API_KEY` or `ANTHROPIC_API_KEY` goes only to the host of its
  default endpoint: another endpoint gets the key of `nlang-api-key` and no
  other, and without one no question is sent to it.
- **The key is never read back.** `nlang-api-key` is accepted on every
  surface, and every read (`get nlang-api-key`, `get_option`) answers
  `set` or `unset`. A key given on the command line is visible in the
  process list and in the shell history, and one typed in the REPL is saved
  in its history file (`.tau_history`): prefer the environment variable.
  Giving a key does not change which provider is detected.
- **`nlang-effort`, `nlang-max-tokens` and `nlang-fallback` apply to
  `anthropic` only.** The effort is one of `low`, `medium`, `high`, `xhigh`
  and `max`. A model the user names gets no effort unless it is set, because
  not every model accepts it. With the fallback on,
  the Anthropic API may answer from another model when the named one declines
  the request.
- **A question without an answer is an error that names its cause, never
  a guess.** No key is a configuration error that names `nlang-api-key`. A
  reply cut at `nlang-max-tokens` and a request stopped by
  `nlang-http-timeout` reached that limit, and the error names it. A
  refusal, a reply cut at the endpoint's own length limit (OpenAI's
  `finish_reason` `length`), an error object, an HTTP error, a request that
  fails otherwise, and a reply that is not a plain yes or no are the error
  "the nlang oracle did not answer the question", with the cause. Such a
  reply is not cached. A plain yes or no is the word alone, in any case,
  with only emphasis or quote marks around it and one `.` or `!` after it
  (`YES`, `No.`, `**yes**`); a reply that goes on after the word (`No
  further detail is given, but ...`) or holds it among other words (`I
  cannot answer with only YES or NO`) could hedge or reverse it, and is
  none.
- **What is sent.** Parsing a constant or an input value sends nothing. A
  decision sends the text of the constants it needs: normalizing one first
  asks the oracle to split its atoms into `and`, `or` and `not`, then asks
  whether it is a contradiction or a tautology. A split is taken whole or
  not at all: a reply with a malformed part leaves the statement one atom. Each statement goes into the
  prompt as a JSON string, so its text cannot close the quotes around it.
- **Changing the provider, endpoint, model or effort drops the cached oracle
  answers**, since an answer of one model is not another's.
- `nlang-http-timeout` is 0 by default, so a request has no time limit; set it
  to stop a request that takes too long. A request it stops ends with the
  error that this limit was reached.
  A request also ends at the time limit of its command, if that comes
  first; a value too large to count in milliseconds is no cap of its own,
  and the command's limit still applies.
  It is a time limit like the others: met during the self-check of a verdict
  (`ltl-self-check-steps`), it gives its own error.

Without a key only the structural layer decides: a constant whose structure
makes it `nothing` or `everything` (`(A) and (not (A))`, `(A) or (not (A))`)
is decided, and any other question is a configuration error that
names `nlang-api-key`. A question the structure of
the phrases settles needs no oracle and keeps its answer: `{nothing}:nlang = 0`
and `{mammals}:nlang = {mammals}:nlang` are `T` without a key.

Elements are written as natural language strings inside `{...}:nlang`:

```
{ mammals }:nlang
{ large birds }:nlang
```

The content inside `{}` for `nlang` is a natural language phrase, with a small
structural layer: `nothing` and `everything` denote bottom and top, and
`not (φ)`, `(φ) and (ψ)`, `(φ) or (ψ)` compose phrases (this is the canonical
form the Boolean operations print).  Any other text is a single atom.

**Requirement**: an API key (`nlang-api-key`, `TAU_NLANG_API_KEY`, or, for
the provider's own endpoint, its `OPENAI_API_KEY` / `ANTHROPIC_API_KEY`) must
be configured for the oracle to answer. A request has a time limit only
when `nlang-http-timeout` (or `TAU_NLANG_HTTP_TIMEOUT`) sets one; by default
it has none. Without a key a question the structure leaves open is a
configuration error that names `nlang-api-key`.

#### `bv` — bit width and unification

The bit width of a bitvector type is mandatory, from 1 to 65535: `x : bv[8]` is
well-formed, while a formula over `x : bv` is an error (see [Constants](#constants)). Each
width is a distinct type, so `bv[8]` and `bv[16]` never unify — unifying them is a
type error, not an implicit widening (use an explicit cast, see
[Bitvectors](#bitvectors)).

Note that `bv` actually denotes a family of types, one for each bit width.
For example, `bv[8]` is the type of bitvectors of width 8, while `bv[16]` is the type
of bitvectors of width 16.

### Type inference

Tau infers types from the uses of a name in its scope. It reports a type
error if those uses require incompatible types.

* A free variable belongs to the formula. A quantifier binds a new variable
  whose uses in its scope determine its type.
* A parameter name belongs to its definition. Its type is shared by the rules
  and calls of that definition (see [The type of a definition](#the-type-of-a-definition)).
* A stream has one type throughout a command, including the bodies of its
  `{ }:tau` constants and the definitions they call.
* A literal can take its type from a comparison or a parameter. An
  [uninterpreted constant](#uninterpreted-constants) has one type at each
  depth of nesting in the command or program.

Tau applies defaults after inference. The default for an ordinary variable
or stream is `tau`. For a bound function the formula must determine
the algebra and the number of arguments (see [Types](#types)).

### Examples

Here are some small examples to illustrate the type inference system:

1. `x = y && y = z:sbf`:
      - `x` is inferred to be of the same type as `y`,
      - `z` is typed as `sbf`,
      - `y` is inferred to be of the same type as `z`, i.e. `sbf`,
      - no type mismatch occurs.

2. `all x:bv[16] x = y`:
      - `x` is typed `bv[16]`,
      - `y` is inferred to be of the same type as `x`, i.e. `bv[16]`,
      - no type mismatch occurs.
3. `all x x = y`:
      - `x` is inferred to be of the default type `tau`, as no type information is present,
      - `y` is inferred to be of the same type as `x`, i.e. `tau`,
      - no type mismatch occurs.
4. `(all x x = y) && x = y:sbf`:
      - `x` is inferred to be of the same type as `y` in the first part, i.e. `tau`, as no type information is present,
      - `y` is inferred to be of type `sbf` in the outer formula which is not compatible with the previous type assigned (`tau`).
      - a type mismatch occurs.
      - the same conjuncts in the other order, `x = y:sbf && (all x x = y)`, are accepted:
      `y` is typed `sbf` before the quantifier is left, so the inner `x` is `sbf`; the
      result depends on the order of the conjuncts.
      - in the body of a predicate that leaves the type of a parameter open both orders are
      accepted: the end of a quantifier decides there only what the quantifier alone uses.
5. `all x (all x x = 1:sbf)`:
      - the inner `x` is inferred to be of type `sbf`,
      - the outer `x` is inferred to be of the default type `tau`,
      - no type mismatch occurs as both `x` are in different scopes.
6. `ex x:bv[1] (x = 1 && !(all x (x = 0 || x = 1)))`:
      - the outer `x` is typed `bv[1]`,
      - the inner `x` is another element with no type information of its own,
      so it is of the default type `tau`,
      - no type mismatch occurs, and the formula is satisfiable, as it is with
      the outer variable renamed to `z`.
7. `ex x x = 1 : bv[8]`:
      - the constant `1` is typed as `bv[8]` (it is the all-ones vector `{255}:bv[8]`, see [`0` and `1` in bitvectors](#0-and-1-in-bitvectors)),
      - `x` is inferred to be of the same type as the constant `1`, i.e. `bv[8]`,
      - no type mismatch occurs.
8. `x:bv[8] = {1}:bv[16]`:
      - `x` is typed as `bv[8]` and the constant as `bv[16]`,
      - the two bitvector widths are distinct types and do not unify,
      - a type mismatch occurs.

## **Abstract data types**

Besides the base types described in [Type system](#type-system), the Tau
Language supports user-defined types, declared with the keyword `type`. A type
definition is a definition like any other (see
[Tau specifications](#tau-specifications)): as part of a specification it is
terminated by `.`, and it can equally be entered on its own in the REPL, where
it persists for the session.

The syntax is:

```
type_def     => "type" name [ ("of" | "/") type_parents ] ("is" | "=") type_body
type_parents => "(" name ("," name)* ")"
type_body    => tuple | type
tuple        => "{" member ("," member)* "}"
member       => name ":" type
```

The spellings `of (...)` and `/ (...)` are interchangeable, and so are `is` and
`=`. Type definitions may reference types declared later in the same
specification — resolution is order-independent.

### Aliases

The simplest form introduces a new name (an *alias*) for an existing type:

```
type byte = bv[8].
```

Anywhere a type annotation is accepted, `byte` means `bv[8]`, so
`x:byte = x:bv[8]` holds. Commands that report values, such as `solve`, resolve
the alias to its underlying type in their output.

A declared type is a new name: a type declared with the name of a base type,
such as `type sbf = bv[8]` or `type int = bv[8]`, is refused, and the message names
it. The names taken are `tau`, `sbf`, `bv`, `int`, `float`, `f16`, `f32`, `f64`,
`f128`, `qint`, `qlt`, `hsb`, `nlang`, `str`, `nat` and `untyped`.

### Tuples

A *tuple* type collects several named members, each with its own type:

```
type Point = {a: sbf, b: sbf}.
```

An equality between two values of a tuple type expands member-wise, and the
expansion happens at parse time, before any normalization: `x:Point = y:Point`
is read as `x.a = y.a && x.b = y.b`.

A tuple is also written by its members, two or more, as in `(x, y)`. The members
are any terms, also tuples. A written tuple stands on a side of `=` or `!=`, as an
argument, or as a member of another tuple. It is compared by position with any
tuple of the same number of members; two tuples of declared types must also agree
in the names of their members. As an argument a tuple counts as its members, in
their order: for `X:Point`, `f(X)`, `f((X.a, X.b))` and `f(X.a, X.b)` are the same.
When choosing how to expand a bare `0` or `1`, Tau prefers a head that
takes the arguments as written to one that takes their members separately.
If the literal fits both a scalar and a tuple parameter, the head declared
later decides its shape, even for a fixed point call. This is a choice of
this version and no rule to rely on. Which rule then applies to the
expanded call is chosen as in [Functions and predicates](#functions-and-predicates).
The other arguments must still fit their parameters.

Beside a temporal operator an equation that begins with a written tuple stands in
parentheses, as in `G ((x, y) = z)`, since `G(x, y)` is a call.

| Command | Answer |
|---|---|
| `valid all x:sbf, y:sbf ((x, y) = (y, x) <-> x = y)` | `T` |
| `valid type Point = {a: sbf, b: sbf}. all X:Point (X = (X.b, X.a) <-> X.a = X.b)` | `T` |
| `valid type Point = {a: sbf, b: sbf}. all f:bf<sbf>[2->1] all X:Point f(X) = f((X.a, X.b))` | `T` |

An individual member is reached with the `.` operator: `p.a` is member `a` of
`p`. Member types may themselves be tuple types, nesting to arbitrary depth,
and a member path then chains accesses: `s.line.p.a`. A member of a tuple stream is a
stream of its own, and on a stream `o` without a tuple type `o[t].a` names such a stream
too: `sat G (o[t].a:sbf = 1 && o[t]:sbf = 0)` is `T`. Member-wise expansion
works at any depth, not only at the leaves, so an equality between two
tuple-typed *members* again expands to all their flattened members. When a
member is accessed on a quantified variable, annotate the variable at the
binder:

```
ex l:Line (l.tag = 0 && l.p.a = 0)
```

An annotation types a variable in the scope that binds it. The annotation of a
free variable types it in the whole formula, even when it is written inside a
quantifier that does not bind it: `n (x != 0) && (ex y (x:Point = 0))` is
`F`. Two different tuple types for one free variable are a conflict, and so
are a tuple type and a scalar type (`x:Point = 0 && x:sbf = 0`). A stream and
a variable of one name are two names: the tuple type of a stream `o[t]` does
not type a variable `o`.

An annotation after a member path types that member, and it must agree with
the member's declared type: with `type L = {b: Point}`, `ex x:L (x.b:Point =
0)` is accepted, while `ex x:Point (x.a:qlt = 0)` is refused. The constants
`0:Point` and `1:Point` are the 0 and the 1 of the tuple type, and they
expand to every member as a bare `0` or `1` does.

An uninterpreted constant may have a tuple type: `<:c>:Point` is one constant
per member, printed `<:c>.a` and `<:c>.b`, and that printed text reads back as
the same constants.

A member of a tuple prints with its type in a formula, `x.a:bv[1] = 1` for
`n x:K != 0` with `type K = {a:bv[1]}`, since the annotation `x:K` that typed
it is not in the printed text. A `.` with a letter right after it and no space
before it is a member path; a `.` that ends a command has a space before or
after it, or the end of the line after it.

`solve` reports one value per flattened member, not a single tuple value.

### Inheritance

A tuple type may inherit the members of one or more other tuple types:

```
type Tagged = {tag: byte}.
type Line of (Tagged) is {p: Point, q: Point}.
```

The parents' members come first, in declaration order, followed by the type's
own members, so `Line` flattens to `tag, p.a, p.b, q.a, q.b`.

Only a type declared with a tuple body inherits: a parent list on an alias,
such as `type E of (Tagged) = bv[8]`, is refused.

### Errors and re-declaration

A type definition is rejected with an error when it declares a duplicate member (including one introduced
via inheritance), a cycle (through members, aliases or parents), or when it
inherits from something that is not a tuple type or is not declared. An
undeclared name in a *member* position is no error of the declaration, since the
name may be declared later, but a formula that uses the type is refused as long as it
names none. A stream definition is
another matter: its type must be a base type or a type declared in the same
specification or earlier in the session, so in the REPL `i:K := in console`
is refused when `K` names no type yet; declare the type first. A definition
is refused the same way: in the REPL `f(x:K) := ...` is refused when `K`
names no type yet, with an error that lists the types there are; declare the type
before the definitions that use it.
`defs <n>` with a position that holds no definition gives the error
"Definition does not exist". A declared
type takes no parameter: with `type Byte = bv[8]`, the annotation `x:Byte[16]`, the alias
`type W = Byte[16]` and the member `{m: Byte[4]}` are refused.

Re-declaring a type name, within one specification or in a later REPL command,
replaces the earlier definition after the warning `type 'Dup' redeclared,
replacing the earlier definition`: the last definition wins. The same holds for repeated stream
definitions (tuple-typed ones included). Note, however, that a declared
stream keeps its type for the rest of a REPL session (see
[Streams](#streams)), so a definition with another type is refused.
A stream and a definition keep the members a tuple type had when they were
declared: a later declaration of the type does not change the member streams
a stream reads, and a call expands a tuple argument by the members the
definition's formal was read with, matched by name, refusing an argument that
lacks one of them.

A tuple parameter of a definition is one parameter per member, in the order of
the type: with `type P = {a:sbf, b:sbf}`, `g(x:P) := x.a = 0` is listed as
`g(x.a:sbf, x.b:sbf) := (x.a:sbf = 0)`, and that text defines the same `g`. So
`g(x:P)` and `g(x:sbf, y:sbf)` are one definition: the later replaces the
earlier, with a warning, since what was typed does not show it. In a call the
tuples must stand where the definition has tuple parameters: with
`k(x:sbf, y:P) := y.a = x`, the call `k(u:P, v:sbf)` is refused, although it
has as many members. A `0` or `1` given for a tuple parameter is the 0 or the 1
of the tuple type: `g(0)` and `g(0:P)` are `g(0, 0)`.

### Tuple-typed streams

A stream may be declared with a tuple type; it then reads and writes all its
members together, as one value, in a JSON-like wire format that nests exactly
like the type declaration (not like the dotted member paths):

```
type Point = {a: sbf, b: sbf}.
i : Point := in console.
o : Point := out console.
always o[t] = i[t]
```

with console input (and output) of the form:

```
{ a: "1", b: "0" }
```

A key may be quoted (`{ "a": "1", "b": "0" }`). Quote each element
value. Write a double quote inside a value twice. For example,
`{ a: "say ""yes""" }` carries the text `say "yes"`. A backslash denotes itself.
The wire literal is complete on its own line. Like every stream value, a
`tau`-valued one included, it needs no terminating period. File streams work the same way, one wire
literal per line.

A specification may also copy just *part* of a tuple between streams, e.g.
`(o[0].a = i[0].a)`. A member the specification does not copy at some time
point is not left dangling: the emitted tuple initializes it to the default
value of that member's own Boolean algebra, which is that algebra's `0`.
Beware, however, that a member the specification never mentions at *any* time
point has no output stream at all, and the tuple, missing one member, is then
never written.

A member can be a function. Give its algebra and number of arguments.
As for a [stream of functions](#streams-of-functions), each entry
is a stream. The entries go in braces under the member's name.
With `type Stock = {m:bf<bv[1]>[1->1], a:bv[8]}` and
`stock : Stock := out console`, `stock[t].m.b0` is `stock[t].m(0)`.
So `valid G (stock[t].m.b1 = stock[t].m(1))` gives `T`.
One call mentions the whole member. For example,
`run 2 steps G (stock[t].m(0) = 1 && stock[t].a = 7)` writes
`{ m: { b0: "1", b1: "0" }, a: "7" }` at both steps.

Many worked examples can be found in
[`demos/demo_4.1-abstract_data_types.tau`](demos/demo_4.1-abstract_data_types.tau).

## **Constant time constraints**

Besides the relations between terms, a formula can also constrain the *time point*
at which it applies. Such a constraint is written in square brackets and compares
a time variable against a constant:

```
time_constraint => "[" ctnvar rel num "]" | "[" num rel ctnvar "]"
rel             => "=" | "!=" | "<" | "<=" | ">" | ">="
```

where `ctnvar` is a time variable (typically `t`) and `num` a non-negative
integer. The constraint evaluates to `T` at the time points that satisfy it and
to `F` elsewhere, so it acts as a guard on the rest of the formula. For example:

```
always ([t <= 3] && o1[t] = 0)
```

is unsatisfiable: its first conjunct fails from step 4 on. A constraint guards
the rest of the formula through an implication instead, so

```
always (([t < 3] -> o1[t] = 0) && ([t >= 3] -> o1[t] = 1))
```

writes `0` into `o1` for the first three time steps and `1` afterwards.

Note that the operand order matters and is *not* normalized: `[t >= 3]` means
"the current time point is at least 3", whereas `[3 >= t]` means "3 is at least
the current time point", i.e. at most 3.

A time constraint may also sit under the operators of full LTL, where it
reads the absolute step: `(o1[t] = 0) until (o1[t] = 1 && [t = 3])` asks `o1`
to become `1` exactly at step 3, and
`(always ([t = 0] -> o1[t] = 0)) && (sometimes always o1[t] = 1)` is
satisfiable.

### Reads before step 0 and the `explicit` command

In `o1[t+1] = o2[t-1*]` each read is a quantifier. The plain read says
there is a step after this one. The star says the comparison holds for
every step one step before this one. On a trace of length one neither
step exists. Asking about every previous step first gives `T`. Requiring
a next step first gives `F`. Tau refuses the comparison if the order
changes the truth of the specification on any trace. Write the intended
order inside the temporal operator: `[t < 1] || o1[t+1] = o2[t-1]` asks
about every previous step first, and
`o1[t+1] = o1[t+1] && ([t < 1] || o1[t+1] = o2[t-1])` requires the next step
first. The self-comparison asks whether the next step exists. If just one step
is missing, both orders agree. Two comparisons with the same text choose
their orders apart.

On an infinite trace the next step always exists. A comparison whose plain
read goes before step 0 has a truth value of its own there, as in
[Lookback initialization](#lookback-initialization), with or without a
starred read in it. `o1[t-1] = o2[t-2*]` is true at step 1, where only the
starred step is missing, and open at step 0. Write
`[t < 2] || o1[t-1] = o2[t-2]` or
`[t >= 1] && ([t < 2] || o1[t-1] = o2[t-2])`, or guard the rule by
`[t >= 1] -> ...`.

A read `x[t-k]` at a step `t < k` asks for a value before step 0, which
does not exist. Every statement of a specification that a decision or a
run takes starts at step 0, and such a read is decided as
[Lookback initialization](#lookback-initialization) says. Before that rule,
a clause started at its deepest lookback instead. `explicit` writes that
older start out.

A read does not depend on that choice when the formula *covers* it: on the
way from the top of the formula to the read, a time constraint makes sure
that `t >= k` wherever the read matters. `G ([t > 0] -> o1[t-1] = 0)`
covers its read, and so do `G ([t > 0] && ...)`, `G ([t < 1] || ...)` and
`always ([t > 0] -> sometimes o1[t-1] = 0)`, since a future operator and a
quantifier keep the bound. A past operator does not keep it, because its
operand is read at earlier steps: write the guard inside it, as in
`G H ([t > 0] -> o1[t-1] = 0)`. At the steps before the guard, `->` is true and
`&&` is false: `F ([t > 0] -> o1[t-1] = 1)` holds at step 0 already, while
`F ([t > 0] && o1[t-1] = 1)` needs a step whose value is 1. Fixed positions
(`o1[3]`), reads at `t`
and forward reads (`o1[t+1]`) need no cover. All time variables name the same step, so `[s > 0]` covers `o1[t-1]` too. The formula `φ` of a semantic
negation `-φ` is a specification of its own: its reads are covered only by
a guard inside it, and they do not move the start of the statement around
it. On infinite traces `explicit -φ` writes the starts of `φ` into it as guards
if `φ` contains no semantic operator. For nested semantic operators, `&&&`,
`|||` or a semantic negation on finite traces, rewrite each operand separately.

The command `explicit <spec>` prints a specification with the start that
the deepest-lookback rule gave each of its statements written into it. Every
read is then covered, so the printed formula starts at step 0 with the
meaning the older start gave. It is the way to carry a specification
written for that start over to the start at step 0:

```
tau> explicit G o1[t-1] = 0
always o1[t] = 0.
tau> explicit (G ([t != 5] -> o1[t] = 1)) && (G o2[t] = o2[t-1])
always ([t > 0] && [t != 5] -> o1[t] = 1) && always ([t > 0] -> o2[t] = o2[t-1]).
```

The statements a formula joins with `&&` form one clause. Its `always`
statements start together at the deepest lookback `K` of any of them. Each
is shifted forward by `K` (every stream offset `+ K`) when none has a time
constraint, a fixed position or a past operator.
Otherwise each is guarded with `always ([t > K-1] -> ...)`, and a conjunct such as `o2[0] = 0`, which reads no
relative stream, keeps an `always` of its own. A bare conjunct (no future
operator) is no `always` statement: it is a statement about its start
(no implicit `always`), asked at its own lookback `k`, as an `until` is. A `sometimes` statement that
reads `k` back becomes `sometimes ([t > k-1] && ...)` or is shifted forward
by `k`. Another statement, such as an `until`, is asked at step `k`:
`sometimes ([t = k] && ...)`. Each alternative of a disjunction is a clause
of its own and starts at its own lookback, always in the guarded form.
Under a negation and on the left of `->` the roles swap: an `always` there
starts at its own lookback, and a `sometimes` there starts with the always
part. For a formula given to `valid`, use `explicit_valid`. It determines
the starts from the clauses of the negation. For a semantic negation
`-φ` both commands rewrite `φ` the same way. The operand of a past
operator is asked from its own deepest lookback on, and
gets its own guard.

Under `--ltl-semantics finite` every statement starts at step 0 already, and
`explicit` writes out what each comparison says at the steps before its reads
exist: `explicit G o1[t-1] = 0` prints `always ([t >= 1] && o1[t-1] = 0).`, a
comparison written as a negation gets `[t < 1] || ...`, and so does one with a
starred read. Nothing is shifted, and `explicit_valid` prints the same.

`explicit` does not rewrite a formula that calls a definition, whether
the definition is in the specification or stored, a recurrence included,
nor one with a call in a `{ }` constant of tau, written or stored in the
history: it refuses with "not rewritten: explicit does not rewrite a
formula with definition calls (...)", naming the first call. Expand the
calls by hand, or write the formula without them. Both commands keep
unused definitions as written.
`explicit p(x) := o1[t-1] = x. G o2[t-1] = 0` prints
`p(x) := (o1[t-1] = x). always o2[t] = 0.`

Both commands refuse a `{ }:tau` constant that reads back and a future
operator under a past operator. On infinite traces they can also refuse
statements under `<->`, `^^`, `?:` or a quantifier, a lookback outside a
statement beside one, and disjunctions whose alternatives would change
the start of a clause. A negated `sometimes` beside an until, release,
weak until or past operator in a formula that reads back can also prevent
the rewrite. The message begins with "not rewritten" and names the reason.

A `{ }` constant reads back when the specification it holds reads a stream
before the current step, `x[t-k]` with `k > 0`: in its main formula, in a
definition that formula calls, or in a `{ }` constant inside them. Such a
specification has no older start to write out over infinite traces: its
statements start at step 0, and a read before step 0 that no time constraint
covers is a value of the past, which the program chooses (see [Lookback
initialization](#lookback-initialization)), so `{ G o1[t-1] = 0 }:tau != 0` is
`T`. A covered read moves the start
of no other statement: `{ G o1[t] = 0 && G ([t > 0] -> o2[t-1] = 0) && F ([t =
0] && o1[t] = 1) }:tau != 0` is `F`, as it is written as an intersection of
three constants. The index of a recurrence
(`f[n](x) := f[n-1](x)`), a definition in the constant that its formula
never calls, a comment and the text of a constant of another algebra (such
as `{ o1[t-1] = 0 }:nlang`) read no stream, and that text holds no
definition call either (`{ h(0) }:nlang`).

## **Pointwise revision**

The special output `u` carries proposed updates. A rule written to `u`
at step `s` can change the run from step `s+1` on. Tau asks whether
one program can meet the update after the steps already played, for
every future input sequence. If it can, the old rules stay in force
as far as they fit with the new ones. A refused update changes nothing.

### Minimal example

`run always u[t] = i1[t]` passes each input straight to `u`. Both
streams have type `tau` by default.

* At step 0 the input `always o1[t] = 1` sets `o1` to 1 from step 1 on.
* At step 1 the input requires both 0 and 1 on `o2`. The set is empty.
* At step 2 the input `always o1[t] = 0` replaces the rule for `o1`.
  The old rule still gives 1 at step 2. At step 3 the new rule gives 0.
  The rule for `u` stays in force.

Here is the run at the prompt.
```
tau> run always u[t] = i1[t]

Execution step: 0

i1[0] : tau := always o1[t] = 1
u[0] := always o1[t]:tau = 1

Updated specification (46 chars): always (u[t]:tau = i1[t]:tau && o1[t]:tau = 1)


Execution step: 1

i1[1] : tau := always (o2[t] = 0 && o2[t] = 1)
o1[1] := T
u[1]  := F
(Warning) An update rule was provided on input stream i1 but the update stream u solved to 0; the rule was not applied

Execution step: 2

i1[2] : tau := always o1[t] = 0
o1[2] := T
u[2]  := always o1[t]:tau = 0

Updated specification (46 chars): always (u[t]:tau = i1[t]:tau && o1[t]:tau = 0)

The new rule takes the place of the old rule of o1.
The rule of u holds at every step.

Execution step: 3

i1[3] : tau := F
o1[3] := F
u[3]  := F

Execution step: 4

i1[4] : tau := F
o1[4] := F
u[4]  := F
...
```
In this output `T` stands for every program and `F` for no program.
Tau specifications are always displayed normalized during execution.
The REPL informs the user whenever an update was done successfully by printing the new, updated specification.
When rules of the running specification give way to the update, the lines after it say at which steps, and
which outputs no rule speaks of there; when none does, nothing more is printed. The lines go by what the rules
say together, and not by how each was typed: with `o1[t] = 1` and `o2[t] = o1[t]` running, the rule of `o2` is
`o2[t] = 1`, and it holds on when an update changes `o1` alone.

The condition is left out when it is long, or when the rules it is about read or give a value of a type
such as `bv[n]`, `int[n]` or `f16` (not `qlt` or `str`); the line then begins with "At a step where they contradict
the new rule". What stays of the old rules, also for an output that the update does not name, is under
[Pointwise revision details](#pointwise-revision-details).

If Tau finds a way to perform the update but cannot open an input or output file it needs,
the run stops and reports the file error. It does not continue under the old specification.
For a program that uses Tau as a library, the step that carried the update is then not taken, and
the run can go on with another one.

What became of an update has four answers. A program that uses Tau as a library reads them from
`last_update` after a step, `update` or `can_extend` (see
[The C++ API and language bindings](#the-c-api-and-language-bindings)):

| answer | meaning |
|---|---|
| `none` | no update was given |
| `applied` | the running specification changed; its revision number is one higher |
| `unchanged` | the running specification already implied the update, whatever was played before; the revision number stays |
| `refused` | the update is not in force, and nothing changed; the reason says why |

An update given twice is `applied` the first time and `unchanged` the
second. With `O`, `H`, `S`, `T` or a step named by a number in it, it can be
`applied` again, since these begin anew with each update. `unchanged` is answered only where it was proved, so an update
that adds nothing and is no rule about a step and the values before it
can still be `applied`. The reasons of a refusal are:

| reason | the update | example |
|---|---|---|
| `unsat` | holds in no trace | `always (o2[t] = 0 && o2[t] = 1)` |
| `restricts-inputs` | has a statement about inputs alone, which no program chooses | `always i7[t]:sbf = 0` |
| `unrealizable` | holds in some trace, but no choice of the outputs keeps it for every input | `always o5[t]:sbf = i7[t+1]:sbf` |
| `type` | gives a stream or a depth-zero constant of the run another type on application | `always o1[t]:sbf = 1`, where `o1` is of type `tau` |
| `open-time` | reads a time `t` outside every temporal operator | `o1[t] = 1` |
| `free-variable` | has a free variable | `always o1[t] = x` |
| `history` | depends on a missing or discarded sample, or needs a skipped input that no single move can handle | `o1[-9] = 1` at step 3, or `always o5[t]:sbf = i7[t-1]:sbf` with a new `i7` |
| `not-taken` | could be kept, but the specification gave `u` the value 0 | a rule on `i0` at a step with `i1[t] = 0`, in a run of `always (i1[t]:sbf = 0 ? u[t] = 0 : u[t] = i0[t])` |
| `parse` | is no formula | `always o1[t] = (` |
| `failed` | was not decided; the report has the error (see below) | |

What an update would break can be asked before it is given. In a program that uses Tau as a library,
`preview` gives the answer `update` would give, and the statements given so far that would lose
steps. A statement is a clause of the first specification or of an update, as it was given; it loses a
step where a run can break it after the update and cannot today, after whatever past. With
`always (o1[t] = 0 && o2[t] = 0)` running, a preview of `always (i1[t] = 0 -> o1[t] = 1)` lists
`always o1[t] = 0`, held as a whole until now, lost where `i1[t] = 0`; `o2` is not mentioned, so its
statement stays and is not listed. After that update, a preview of `always (i2[t] = 0 -> o1[t] = 1)`
lists `always o1[t] = 0` again, now as one that has given up steps before, with the steps it would
lose beside those: `i2[t] = 0 && i1[t] != 0`. A statement with a goal, as `sometimes o1[t] = 1`, is
listed without a condition, since no single step breaks it, and one that is met is not listed. A
statement that gave an output its value under a condition is no longer asked about once a later
one has given that output a value under the same condition or a wider one. The run stays as it is.

At a prompt of the REPL the same question is `preview` and the update, in place of the update:

```
i0[1] : tau := preview G (i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)
The update would be taken.
No longer holds as a whole:
  always o1[t]:bv[1] = 0
    where i1[t]:bv[1] = 1
Every other statement stays.
i0[1] : tau :=
```

An update takes effect after the step it is given at. So the other inputs of the step are asked
for first, and are then not asked for again; the answer is the one for the run after this step,
which is taken with no update (`F`) at this prompt. Whether the specification passes the input on to
`u` is not looked at: `u[t] = 0` where `i1[t] = 0` still refuses an update that `preview` finds good.

The word `preview` can still be a name. For example, at the prompt for
`i0` in `run 2 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0)`, give
`preview := out console. o1[0]:bv[1] = 1.` and then `F`. The first
line declares a stream and gives an update. The run writes 0 then 1 on `o1`.

A rule on an input is an offer at the step that reads it for `u`,
even if the specification sets `u` to 0 instead. The run checks the type
when it reads the input. A conflict is an error of that step, which is
not taken, and the run goes on with the next value. A row of a file cannot be given again: there a rule that
is no formula, or conflicts, ends the run with the error (see [Streams](#streams)).

No other update ends a run, whoever wrote it: one that is not decided, that takes too long or that
Tau cannot compile is `failed`, its errors are printed as warnings, and the run goes on under its rules.
That an update is `failed` because Tau could not decide it is a fault of Tau and not of the
update: please report it. Set
`update-time-limit` where others can send updates, to the seconds one may take: without a limit, an update that
is hard to decide holds the run up. Under a `time-limit` or a `memory-limit` an update gets at most half
of what is left of it, so that the run can go on after it.
An error opening a file needed by an accepted update still stops the run, as described above.

The streams of an update are the streams of the run: one namespace, one type per stream. A stream an
update names without a type takes the type the session gives it (the run's type), and one the session
has no type for is of type `tau`, also one declared without a type (`temp := in console`): the first
update that names it gives it its type. A stream that only a constant of type tau names, as `o1` in
`run u[2] = { always o1[t] = 1 }:tau`, has its type from the start of the run, before the update is
played. A stream of the running specification keeps its type, so an update that
annotates it with another type is refused with a type error that names the stream and both types. In
`run always (u[t] = i1[t] && o1[t]:sbf = 0)`, the input `always o1[t] = 1` for `i1[0]` is applied, its
`o1` being the run's `sbf` stream; `always o1[t]:tau = 1` is refused with `o1:tau in the input, o1:sbf
in the run`, and the step asks for the input again. The API's `update` and `can_extend`
type a revision the same way. On application, a constant at the top level of the
update must agree in type with the same name in the run. A constant inside a
nested value has its own type (see [Uninterpreted constants](#uninterpreted-constants)).

An update is a specification, so its time `t` must stand under a temporal operator as well. The input
`o1[t] = 1` for `i1[0]` is refused as too open, with the error the API's `update` gives, and no update is
performed; the run goes on under its specification. Write `always o1[t] = 1` instead.

The streams of a constant of type tau are the same streams too, at any depth of nested constants and
in the leaves of `-`, `&&&` and `|||`. Before any of its constants is read, a command or a specification
is typed once together with the bodies of all its constants, so that a stream has one type in all of
them. A type the session gives a stream binds, as in any command, also a declaration earlier on the same
line: the text of the command (its formula or any constant, at any depth) types only the streams the
session leaves untyped, and a stream nothing types is of type `tau`. A block is then read
with those stream types and the constant types at its depth. Each command of an input
line is typed against the session as the commands before it left it.
The types that inference finds last for the rest of the line: a question on one line does not
type the streams of the next line. A declaration of a stream and a definition that reads it keep theirs. In
`run always (o1[t]:sbf = 0 && u[t] = { always o1[t] = 1 }:tau)`, also in a fresh session, after
`o1 : sbf := out console`, or once a run of `o1[t]:sbf` is going, the `o1` of `{ always o1[t] = 1 }:tau`
is that `sbf` stream, and the update it carries is applied; in
`always (o1[t] = 0 && u[t] = { always o1[t]:sbf = 1 }:tau)` the formula's `o1` is that `sbf` stream too;
`{ always o1[t] = 0 }:tau = { always o1[t]:bv[1] = 0 }:tau` is `T`. A stream given two types is a type
error: by the text, as in `always (o1[t]:sbf = 0 && u[t] = { always o1[t]:tau = 1 }:tau)`, or by the
session and the text, as `sat always (o1[t] = o3[t] && u[t] = { always o3[t]:bv[1] = 0 }:tau)` after
`o3 : sbf := out console`, exactly as `sat always o3[t]:bv[1] = 0` is there; and with `o1` declared `bv[1]`
and `o2` declared `sbf`, the value `{ always o1[t] = o2[t] }:tau` is refused, and as an input it is refused
and asked for again. An input that gives a stream another type is refused,
even when the type is given on the other side of a comparison. With `o1`
declared `sbf`, the input `G (o1[t] = {3}:bv[16])` gives
`o1:bv[16] in the input, o1:sbf in the run`. This check sees only streams
written in the constant itself, not those reached only through a definition.

### The *this* input stream

`this[t]` gives the running specification at step `t`. Tau supplies
it as an input. For example, `always (u[t] = i1[t] && o1[t] = this[t])`
writes it to `o1`. Its constant symbols stay in the text, including
in a condition that says where an older rule still holds. See
[Uninterpreted constants](#uninterpreted-constants).

At each step Tau substitutes the values already played into the current
specification. This includes fixed reads before `t` and inputs at `t`.
It does this also on steps where the specification has not changed. With
`o1[0]:bv[1] = 1 && G(o3[t] = this[t])`, `this[0]` still holds the constraint on `o1[0]`, which
step 0 has to meet, and from step 1 on it does not: the run played `o1[0]` as 1, which makes the
constraint `T`.
A rule for one step keeps both its guards until that step is over: `[t = 1] -> o1[t] = 1` stands in
`this[1]` as `o1[t] = 1 || [t > 1] || [t < 1]`, which asks nothing of `o1[0]`.

What the past operators of a running rule remember goes into the text when an update is taken, also
for a rule that the update leaves alone. When `this[t]` is compared or given back to `u`, they begin
anew, as in any value.

### A rule that no update can remove

An update takes the place of whatever contradicts it, a rule on `u` too. A rule lasts when each
update that `u` can take implies the rule, the part of it that speaks of `u` included. A `{ }:tau`
constant cannot contain its own text, but a stream can hold it from step to step:

```
tau> i1:tau := in console
tau> ok:tau := out console
tau> k() := { always (ok[t] = ok[-1] && u[t] <= ok[-1] && (o2[t-1]:bv[1] = 1 -> o1[t]:bv[1] = 0)) }:tau
tau> run always (ok[t] = k() && o2[t]:bv[1] = 1 && o1[t]:bv[1] = 0 && ((i1[t] <= k()) ? u[t] = i1[t] : u[t] = 0))
```

The rule here is that `o1` is 0 where `o2` was 1 one step before, and `ok` holds it. In an update
`ok[-1]` is the value of `ok` at the step that brought the update. So an update that implies the rule
keeps `ok` as it was and lets through only updates that imply the rule again.

- `always (u[t] = i1[t] && o1[t]:bv[1] = 0)` is not taken. It says nothing of `ok`, and it would let
  any later update through.
- `always (ok[t] = ok[-1] && u[t] <= ok[-1] && (o2[t-1]:bv[1] = 1 -> o1[t]:bv[1] = 0) && o3[t]:bv[1] = 1)`
  is taken: it is the rule and one wish more.

For a rule of your own, write `(RULE)` in its brackets in the place of `(o2[t-1]:bv[1] = 1 -> o1[t]:bv[1] = 0)`.
Without them `A && B && P -> Q` is read as `(A && B && P) -> Q`, and an update can then drop all of it.

The program can also add the rule to each update itself:

```
tau> k() := { always (ok[t] = ok[-1] && u[t] = i1[t] & ok[-1] && (o2[t-1]:bv[1] = 1 -> o1[t]:bv[1] = 0)) }:tau
tau> run always (ok[t] = k() && u[t] = i1[t] & k() && o2[t]:bv[1] = 1 && o1[t]:bv[1] = 0)
```

Then an update need not repeat the rule: `always (o2[t]:bv[1] = 1 && o3[t]:bv[1] = 1)` is taken, and
`always o1[t]:bv[1] = 1` is not. With `u[t] <= ok[-1]` in the rule, the update
`always (ok[t] = ok[-1] && u[t] = 0 && (o2[t-1]:bv[1] = 1 -> o1[t]:bv[1] = 0))` is taken and keeps every
later update out. With `u[t] = i1[t] & ok[-1]` no update can do that.

Write the look-back of such a rule without `[t > 0]`, so that it binds the first step of an update
too: that step reads the last step before the update, so after a step with `o2` = 1, `o1[0]:bv[1] = 1` beside the rule has no program and is
refused. Behind `[t > 0] ->` the rule says nothing of that step, and the same update sets `o1` to 1.

The rule binds the steps of each update, not what an earlier update still owes. Written forward, as
`o2[t]:bv[1] = 1 -> o1[t+1]:bv[1] = 0`, it does not reach from the last step before an update to the
first step of the update.

What a rule has to remember over updates stands on a stream. `O` and the other past operators begin
anew with each update that is taken, so under them the rule would forget. Here `o9` is an alarm: once
it is 1 it stays 1, and `o1` is 0 with it.

```
tau> k() := { always (ok[t] = ok[-1] && u[t] <= ok[-1] && (o9[t-1]:bv[1] = 1 -> o9[t]:bv[1] = 1) && (o9[t]:bv[1] = 1 -> o1[t]:bv[1] = 0)) }:tau
tau> run always (ok[t] = k() && o9[t]:bv[1] = 1 && o1[t]:bv[1] = 0 && ((i1[t] <= k()) ? u[t] = i1[t] : u[t] = 0))
```

The first step of an update reads at `o9[t-1]` the last step before the update. With
`(O (o9[t]:bv[1] = 1)) -> o1[t]:bv[1] = 0` in the place of the two conditions, an update that repeats
the rule and keeps `o9` at 0 may set `o1` to 1.

### Freezing a value

In an update, `i2[-1]` is the value that `i2` has at the step that brings the update. So an update
keeps a value of the present step for later steps:

```
tau> run always (i1[t]:bv[1] = 1 -> u[t] = { always o1[t]:qlt = i2[-1]:qlt }:tau)
```

Where `i1` is 1, the value of `i2` is frozen: `o1` repeats it from the next step on, until `i1` is 1
again. This is the freeze operator of temporal logic with data, and Tau writes it with `u`.

Updates that agree with the rules in force add to them, so frozen values add up. Over a type with
infinitely many values, such as `qlt` or `sbf`, a specification that updates itself can in this way compute
what any program computes. Each step of a run is decided, but what such a run will do in the end,
for instance whether it ever reaches a given state, is not decidable in general.

### Pointwise revision details

**What stays.** There is one running specification, and an update leaves one: older updates are not
kept beside it. How much of the running rules stays beside the update is told by what the two ask of a
step, for its input and the values played before, and not by how they are written:

1. The outputs fall into the smallest groups that neither the running specification nor the update
   ties together: what each of the two asks says the same, after every past, as one rule for each
   group. `o1[t] = i2[t] && o8[t] = i2[t]` ties nothing, `o1[t] = o8[t]` ties the two. A group the
   update says nothing about plays on as it did.
2. In a group, a step at which the running rules can hold as well comes before every other.
3. Where there is none, or several, the step comes first after which the fewest outputs have to
   change, counted over this step and all steps to come, whatever the inputs will be. An output
   changes where the step differs from one that the running rules allow. Where that leaves several,
   or no number is enough, as when an output has to change again and again, the fewest changes at
   this step come first, then those at the next step, and so on.
4. What is equally good stays, all of it: the run chooses there as it does in any specification.

Read each rule as the body of `always`, except for the union, which is
written out. All data streams have type `bv[2]`. The last column uses
ordinary numbers and the default output choice.

| Running rule | Update | What is played |
|---|---|---|
| `o1[t] = i2[t] && o8[t] = i2[t]` | `o1[t] = 0` | `o1 = 0`, and `o8 = i2` as before: the two are equal but not tied |
| `o1[t] = i3[t]` | `o1[t] != 3` | `o1 = i3` unless `i3` is 3. Then 0 by default, with 1 and 2 also allowed |
| `o1[t] = 0` | `i2[t] = {1} -> o1[t] = {1}`, then `i2[t] = {1} -> o1[t] = 3` | 3 where `i2` is 1, and 0 elsewhere |
| `o1[t] = i2[t] && o2[t] = o1[t]` | `o1[t] = 0` | `o1 = 0`, and `o2 = i2`: that is what the rules together say of `o2`. For an `o2` that follows the new `o1`, say `o2[t] = o1[t]` in the update again |
| `o1[t] = {1} && ([t > 0] -> o2[t] = o1[t-1])` | `o1[t] = 0` | `o1 = 0`, and `o2` is 1 once more and then 0 |
| `o4[t] = 3 && o1[t] != 0` | `o4[t] = o1[t-1]` | `o1 = 3` from the first step of the update |
| `[t > 0] -> o1[t] = o1[t-1] + {1}` | `o1[t] != 0` | After a 3, with wrapping arithmetic, 1, 2, 3, 1, 2, 3, … |
| `o1[t] = {1} && o2[t] = {1}` | `{ G (o1[t] = 0) }:tau \| { G (o2[t] = 0) }:tau` | `o1 = 0` and `o2 = 1`. After a further update `o1[t] = {1}`, `o2 = 0` |

The result is a specification like any other. So what an earlier update took away does not come back by
itself, and what a rule said beside others is no longer told apart: in the row with `o4`, `o1 = 3` runs then, and
the update `o1[t] != 3 && o1[t] != 2` leaves 0 or 1, although `o1[t] != 0` was asked at first. Say in the
update what is to hold.

A running rule gives way only where the update contradicts it, so it has to be read for that. Where it can no
longer be read, as a sum that needs more bits than the widest type once `bv-widening` is turned on, the update
ends with that error and nothing changes, also when the update alone settles the output.

**An update that is a union** takes the side for which the least gives way and keeps to it for every input.
The order of the sides does not matter. Equally good sides all remain in
`this`. A later update can choose another one. A side broken by the steps
already played is reconsidered only if every unbroken side is ruled out.
A common continuation with the update from some step on for even one input
sequence keeps an unbroken side in play. The run chooses among sides in [execution order](#execution),
taking the first answer for the least inputs where the answers differ.
With `o1[t] = 0` running, `{ G (o1[t] = i1[t]) } | { G (o1[t] != i1[t]) }`
plays `o1 = i1`.

A past operator on an alternative still follows the steps played while
the run uses another alternative. Where its truth depends on an input
that no step has read, since the alternative played did not need it, the
next update that meets the union drops that alternative. So does an
alternative that no program can keep, whatever the value of a step was
that the run does not have. Where such an alternative has programs that
depend on that value, the update is refused. For an unread
input in the proposed update itself, see [Steps without a value](#steps-without-a-value).

A goal on other outputs leaves the alternatives open. So does a
complement on other outputs that predicts an input.

**An update about some steps** is a rule that asks something at these steps only. The running rules give
way there and hold on: with `always o1[t]:bv[1] = 1` running, the update `o1[0]:bv[1] = 0` plays 0 once,
and then 1 again. A rule that reads the step before goes on from the value the update sets, and a rule can
prepare for a step that it knows of: with `always ([t > 0] -> o2[t]:bv[2] = o1[t-1]:bv[2])` running, the update
`o2[2]:bv[2] = {1}:bv[2]` plays `o1 = 1` at the step before the one it names, and no rule gives way.

If a set says nothing after a last step, its complement needs a
violation by that step. This holds also when the set reads steps
already played. For example, the update
`{ o1[0]:bv[1] = 1 }:tau'` requires a program that can write 0
on some input at the first step. It asks nothing of later steps.

**A rule with a past operator** (`O`, `H`, `S`, `T`) gives way and stays like any other, and what the
operator remembers goes on, whatever an update sets. With `always (o1[t]:bv[1] = 1 <-> O (i1[t]:bv[1] = 1))`
running, the update `o1[0]:bv[1] = 0` plays 0 once, and at the next step `o1` tells again whether `i1` was
ever 1.

**Goals.** Revision treats `sometimes A`, `always sometimes A`,
`always (A -> sometimes B)` and `A U B` as goals. Until also requires A at
each step before B. A running goal stays as a whole if a program can keep
it beside the revised rules. Pending requests count too. With
`always (i1[t]:bv[8] = 2 -> F o1[t]:bv[8] = 2)`, a request made before
an update still requires a response if it can be met under the revised rules.
When not all can stay, they are asked one after the other in the order written.
A choice between goals, `(F a) || (F b)`, is one statement: it is kept or given up as one, and it is met when one of its goals is. A goal of the update is
asked first beside all that its rules leave. Where that has no program, each goal `sometimes A` is met
at the first step at which it can be whatever the inputs, one after the other in the order written, and
the older rules give way for that step only: with `always o1[t] = 0` running, the update
`sometimes o1[t] = 1` plays 1 at the next step, and then 0 again. How long a goal waits, and how
much of the old is kept beside a goal, may change.

**Other statements.** A choice between statements, as `(always A) || (always B)`, one that reads the same
fixed step again and again, as `o1[t] = o1[5]`, a past operator under a quantifier, and rules that Tau
cannot compare are not told by a step and the values before it. Beside these, and where a rule with a past
operator meets a goal of the update, the run takes the first of the following that has a program
from the values played:

1. the update with the running statements as they are;
2. the update at every step, and the running rules at each step where the two have a common answer,
   `update && ((ex [outputs] update && rules) -> rules)`;
3. the update alone, with a warning.

When Tau cannot decide whether one of them has a program, none after it is taken and no update is
performed: it is `failed` (see above). Tau tries the clauses of an `||` in written order. When all
required samples are available, it prefers a union operand compatible with
the running specification regardless of order. A statement in which
one temporal operator stands within another is kept or lost as a whole, or revised by a statement of the
update with the same operator.

With the option `revision-by-rule` on (off by default), a specification that defines its outputs one after the
other, `o2` from `o1` and the steps before, is revised by its rules as they are written instead: the update
takes the place of the rule of an output it speaks of where they contradict each other, and the rules of
the others hold on. So in the row above with `o2[t] = o1[t]`, `o2` follows the new `o1`. The rules that an update
brings are read by its value, not by its words: `o1[t] = 0 && o2[t] = o1[t]` is the value `o1[t] = 0 && o2[t] = 0`.
The run then also says when nothing settles what an output is where its rule gives way.

**The parts an update does not touch** play on as if there had been none: their rules, time constraints and
goals read the clock and the values of the run as before. With
`[t > 0] -> u[t] = this[t]`, which writes the running specification back at every step from step 1 on, a
counter goes on counting. Without the guard, `this[0]` still holds a start such as `o1[0]:bv[4] = 0`. As an update this is a
demand on its own first step, `o1[1] = 0`, and the counter starts again.

**The time of an update.** An update written at step `s` holds from step `s+1` on, which is its step 0: its
`o1[0]` is `o1[s+1]`, and its `[t > 3]` begins to hold at step `s+5`. The running specification keeps its
own clock, and the revised one is printed on that clock.
- No clock of the language counts from the start of the run. A number kept on a stream does (see Past
  operators below).
- `o1[-k]` is the value at step `s+1-k`: `o1[-1]` is the value of the step that wrote the update.
- A rule that looks back reads the values the run played, and does not wait: `always o1[t] = i1[t-1]` asks
  `o1[s+1] = i1[s]`, and `always o1[t]:bv[2] != o1[t-1]:bv[2]` asks `o1[s+1] != o1[s]`.
- An update that starts a sequence of its own needs a guard, as a specification does:
  `always (([t > 0] -> o1[t]:bv[4] = o1[t-1]:bv[4] + {1}) && o1[0]:bv[4] = {5})` counts from
  `o1[s+1] = {5}`. Without the guard it also asks `o1[s+1] = o1[s] + {1}`, and is refused unless
  `o1[s] = {4}`.
- A read ahead relates steps of the update alone: `always o5[t+1]:bv[1] = i5[t]:bv[1]` leaves `o5[s+1]`
  free.

Resetting the interpreter in the library starts the revised specification at step 0.
A constraint on a step already played can have disappeared, and a fixed read of
that step can have been replaced by its value. If no surviving rule or new constraint
fixes `o1[0]`, the new run is free to choose it. The REPL command `reset` clears the session.

An update can be refused because of the last value played. After `o1[s] = 0`,
both `always (o1[t]:bv[1] = o1[t-1]:bv[1] && o1[t]:bv[1] = 1)`
and `always o1[t-1]:bv[1] = 1` are refused. Both require `o1[s] = 1`.

### Steps without a value

By default the run keeps the last 32 steps for updates. Set
`revision-history-steps` before playing them, for example to 40 for a
longer history or to 0 for all steps. An update is refused where the set of
its programs depends on a value that is no longer kept.

* **An input the run skipped** has one unknown value at that step. That is a
  choice of this version: before, a comparison with it was false.
  This includes an input introduced by the update. Every read of that
  input at that step uses the same value, even in different sets or on
  different paths. That stays so when the run no longer keeps the step. The update needs one program that works for all those
  values. A running rule can give way at that step. With a new `i2`, `G (i2[t-1]:bv[1] = 1 -> o1[t]:bv[1] = 1)`
  requires 1 on `o1` at the first step. `G (o1[t]:bv[1] = i2[t-1]:bv[1])`
  is refused. No first output can copy both bits. On refusal Tau asks
  whether some value of the input would help. It names the input if
  the answer is yes or it cannot decide. If no value would help, the
  message can give just the refusal.
* **A discarded sample** also has one unknown value per stream and step.
  Nobody knows its value now. It counts as one fixed value that the program
  cannot read, and the update is taken when the set of programs is the same
  whatever that value was. Two reads of that bit still agree. At the start of an update `i2[-2]` and `i2[t-2]`
  name the same step. A star changes nothing here, for the step had a value.
  For a union, a complement or another operation on several texts, the
  question is asked of the set they make together, with one value in all of
  them. So a set and its complement make 1, whatever the
  sample was.
* **A step before the run or before an output existed** has one unknown
  value as well, and is treated as a discarded sample is: the update is
  taken when the set of programs is the same whatever that value was. Only
  the set counts, not how it is written. With a new `o9`,
  `o9[t-1]:bv[1] = 1 || o9[t-1]:bv[1] != 1` asks for nothing, so an update
  can say it. After `o1[s] = 0` the new `o9` does not matter in
  `always (o1[t-1]:bv[1] = 0 || o9[t-1]:bv[1] = 1 || [t > 0])` either. But
  `always ([t = 0] -> (ex x:bv[1] ((o9[t-1]:bv[1] = x) <-> x = 0)))` is
  refused. At its first step it says `o9[t-1] = 0`, and nobody knows
  whether that was so. A specification that starts at step 0 follows
  another rule: there each comparison that reads a step before step 0
  is true or false on its own ([Streams](#streams)).
  Each entry of an output [stream of functions](#streams-of-functions)
  is an output of its own. So `ex a:bv[1] o9[t-1]:bf<bv[1]>[1->1](a) != 0`
  holds after `o9[s](0) = 1`, also if no step played `o9[s](1)`.

The operands of a union, a complement or a symmetric difference read the
steps before the update in the same way.
`{ always o2[t]:bv[1] = o2[t-1]:bv[1] }:tau | { always o3[t]:bv[1] = 1 }:tau`
either keeps the value `o2` has when the update comes, or sets `o3`.

For an update written at step `s`, a guard can leave step `s+1` free. With
`always ([t > 0] -> o5[t]:bv[1] = i5[t-1]:bv[1])` the first copy is
`o5[s+2] = i5[s+1]`. A star makes the comparison true where its read
is missing, also beside a plain read that is missing too, and `!=`, its negation, false. In a stream of functions
that is where the arguments select a missing entry: after
`o9[s](0) = 0` alone, `o9[-1*](a) = 1` is false at a = 0 and true at
a = 1. With `o9[s](0) = 1` alone it is true at both arguments.

`always o5[t]:bv[1] = i5[t-1*]:bv[1]` leaves `o5[s+1]` free when
`i5` is new or was skipped at step `s`. When the run has `i5[s]`,
the rule copies it at step `s+1`. A fixed read
can also carry a star, as in `o1[-3*]`. In a value that `u` takes at a
later step (`u[t] = i1[t-1]`), in a complement or in a symmetric
difference, a star is read as in a constant or definition: a starred
lookback is refused unless the [restrictions on starred
reads](#streams) allow it. A one-step
lookback there needs no guard in an update, whose first step reads the step
before it. In a text that begins a run write
`[t > 0] -> o3[t]:bv[1] = o2[t-1]:bv[1]`.

**Past operators in an update do not see the past of the run.** `O`, `H`, `S` and `T` in an update begin at
the update's own step 0, however long the run has been going. After `i1[0]:bv[1] = 1` the update
`G (o1[t]:bv[1] = 1 <-> O (i1[t]:bv[1] = 1))` plays `o1` = 0 until `i1` is 1 again. An update that repeats a
running rule starts its past operators anew too, and so does a statement that the specification quotes in
`{ }`, when it is taken as an update. Of the steps before it, an update sees only those that it names: a
fixed step such as `o1[-3]`, or a lookback such as `o1[t-1]` at its first step. A running rule that an
update leaves alone goes on with what its past operators remember.

**To let updates use the past, record it on a stream in the original specification:**

```
tau> i2:tau := in console
tau> run (o9[0]:bv[1] = 1 <-> i1[0]:bv[1] = 1) && G ([t > 0] -> (o9[t]:bv[1] = 1 <-> (i1[t]:bv[1] = 1 || o9[t-1]:bv[1] = 1))) && G (u[t] = i2[t])
```

Here `o9` is 1 from the first step at which `i1` is 1. The rule goes on through later updates that leave `o9`
alone, and an update reads it: `G (o9[t]:bv[1] = 1 -> o1[t]:bv[1] = 0)` holds `o1` at 0 from its first step
on. To remember an event however long ago it happened, start recording it in the original specification.

| to remember | at step 0 `o9` is 1 where | at each later step |
|---|---|---|
| `O q` | `q` | `q \|\| before` |
| `H p` | `p` | `p && before` |
| `p S q` | `q` | `q \|\| (p && before)` |
| `p T q` | `q` | `q && (p \|\| before)` |

`before` stands for `o9[t-1]:bv[1] = 1`. The number of steps that the run has played is kept in the same way:
`o8[0]:bv[8] = 0 && G ([t > 0] -> o8[t]:bv[8] = o8[t-1]:bv[8] + {1}:bv[8])`. A `bv[8]` counter is 0 again at
step 256. Where it is enough to tell the first steps apart, let it stop at the largest number you need:
`o8[0]:bv[3] = 0 && G ([t > 0] -> (o8[t-1]:bv[3] < {5}:bv[3] ? o8[t]:bv[3] = o8[t-1]:bv[3] + {1}:bv[3] : o8[t]:bv[3] = {5}:bv[3]))`
counts to 5 and stays there. A record that no update may
change stands in [a rule that no update can remove](#a-rule-that-no-update-can-remove).

### Comparing updates

A comparison of `u` is the comparison of an output of type `tau`, in a run
as in `sat` and `valid`. Two values are equal when they hold the same
programs for every value of the samples that they read by name before their
step 0 (see [Lookback initialization](#lookback-initialization)), `<=` is
inclusion for every such value, and `!=` negates `=`. Neither the steps a run has played nor
the inputs and outputs of the step that writes `u` change the answer.

| Command | Answer |
|---|---|
| `sat G (o2[t]:bv[1] = 0 && u[t] = { o2[-1]:bv[1] = 1 }:tau && u[t] = 0)` | `F` |
| `sat G (o2[t]:bv[1] = i2[t]:bv[1] && u[t] = { o2[-1]:bv[1] = 1 }:tau && u[t] != 0)` | `T` |

Where `o2[-1]` is 1 the written value has a program. So it is not 0, and
`!=` holds where `=` does not.

`O`, `H`, `S` and `T` in a value begin at the value's own step 0, as in an
update that is taken. So `{ always O (o1[t]:bv[1] = 1) }:tau` and
`{ always ([t = 0] -> o1[t]:bv[1] = 1) }:tau` are equal. Of the past a value
sees only the samples that it reads by name before its step 0, as `o1[-3]`, or
`o1[t-1]` at its first step.

Each of these samples is one unknown value, the same in all values that are
compared. For example, no program can satisfy
`o9[-1]:bv[1] = i2[0]:bv[1]`. For either past bit the input can be the
other bit.

**Taking an update** is a separate question, and there the steps played
count. The reads of a value are anchored at the step that writes it to
`u`: `i2[-1]` is the value of `i2` at that step (see
[Pointwise revision](#pointwise-revision)). This holds for a value read from an
input, a constant in the rule and a value passed on by an earlier update.
All parts of a union or intersection use that same step. In
`run always u[t] = i1[t] & i2[t]` the update must meet both proposals.

Storing the value earlier does not set its start. For example,

```
tau> run 3 steps G (o1[t]:bv[1] = 0) && o2[0]:bv[1] = 0 && o2[1] = 1 && o4[0]:tau = { o2[-1]:bv[1] = 1 && o1[0]:bv[1] = 1 }:tau && u[1] = o4[0]
```

The run writes 0, 0, 1 on `o1`. The value stored at step 0 reaches
`u` at step 1. Its `o2[-1]` sees `o2[1]` and its `o1[0]` sets `o1[2]`.
A quoted update can be the only place that asks for an input of the
run. The run reads that input too.

To take the update, this version asks for one program that works for
every reading of the inputs that the run skipped. That is a choice of
this version: before, a comparison with such an input was false. Different
sides of a union can supply that same program for different readings. For a step before an output existed
see [Steps without a value](#steps-without-a-value).

For example, declare `i0:tau := in console` and give `i2[-1]:bv[1] = 1`
at the first prompt and `F` at the second.

```
tau> run 2 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0 && (o3[t]:bv[1] = 1 <-> u[t] = 0))
```

The run writes 0 then 1 on `o3`. The first offer has a program after a
past with 1 on `i2`, so it is not 0. The run refuses it because no
program can make the bit have been 1. The second offer is 0.

An output that the offer reads does not change the comparison either.
With the same declaration enter
`run 2 steps G (u[t] = i0[t] && (o1[t]:bv[1] = 1 <-> u[t] = 1))`
and give `o1[-1]:bv[1] = 0`, then `T`. The first offer is not 1, since a
past can end with 1 on `o1`, and the second is. The run writes 0, then 1.

Only a value or an update may name a fixed step before its start.
`sat` and `run` refuse `o1[-1]` with "the stream position o1[-1]:tau
is before step 0, which no run plays".

## **Reserved symbols**

Tau Language has a set of reserved symbols that cannot be used as identifiers.
In particular, we require that `T` and `F` are reserved for truth values in Tau specifications
(no variable name starts with one of them; a function or a predicate may be named `T`, and a type `T` or `F`)
and `0` and `1` stand for the corresponding Boolean
algebra elements. An unindexed call to `min` or `max` with two arguments
always denotes the [builtin](#bitvectors). Tau warns when a definition
would be hidden by that rule. The names of the other builtin
operations on numbers, `abs`, and `sqrt`, `floor`, `isnan` and the others of
[Floating point](#floating-point), are not reserved: a function or a predicate you
define with such a name and as many arguments as the call has is what the call
means, as in `abs(x:sbf):sbf := x'`, and the builtin is meant where there is none.
A tuple counts as many arguments as it has members: after `type P = {a:sbf, b:sbf}`
and `abs(p:P) := p.a = 0`, the call `abs(p)` is that predicate, and `abs(x)` of a
number the builtin.
As for any name, it may be defined after the definitions that call it, if the
builtin takes the types they give it; otherwise they are refused until it is.
A definition that is read again for this keeps the modes it was typed in
(`overflow`, `rounding`, `charvar`).
The prefix temporal operator words `G`, `F`, `O`, `H`, `always`,
`sometimes`, `once` and `historically` are reserved too: `G(p(x))` is the
operator `G` over the formula `p(x)`, the same as `G (p(x))`, and a
definition named by one of these words is refused. Only these exact words are
reserved: a name that merely starts with one, such as `Ok`, `Gate` or
`alwaysOn`, is an ordinary name, and `Ok(1)` calls it, in a term too, as
`Ok(1) = 0`, where a function `Ok` is defined, whatever the number of its arguments.
In the same way `Ok[t]` is the
stream `Ok` where that is declared, and else the operator `O` over `k[t]`.

Tau reserves every stream name that starts with `w_`, `o__ltl_s`, `o__ltl_ms`,
`o__ltl_ctr` or `o__zero_` and is longer than that, as `w_a`, and every name that
starts with `_e` or `_f`. Stream definitions, `run`, `realizable`, `unrealizable`, `unrealizable_core`,
`explain`, `ltl`, `sat`, `unsat`, `valid` and `gen --aiger` refuse reserved
names. The same restriction applies inside values of type `tau`.
Each command reads its input in full and as written, including the
main formula and every definition given with it, called or not, before
simplification could fold the name away. A definition entered in the REPL is
refused when it is entered. A name Tau gives its own streams is never the
user's: the input is checked once, before Tau adds any.

# **Command line interface**

Tau-lang ships one executable, `tau`, with two roles:

- **interpreter / REPL** — runs a specification by solving each time step
  through the core solver pipeline.  Best for REPL use, spec authoring, and
  executing specifications dynamically.
- **`tau gen` / `tau codegen` / `tau compile`** — the ahead-of-time compiler.
  `tau gen` reads a specification file, prepares its execution as `run`
  does, and writes a standalone CMake project.  `tau compile` does the same
  and then builds the project into a program that makes the moves `run`
  makes (see
  [`tau gen` and `tau compile`](#generate-and-compile-a-spec-tau-gen-tau-codegen-tau-compile)).

Both roles share the same spec format.  Use whichever matches your deployment
story.

## `tau` — interpreter and REPL

The general form of the tau executable command line is:

```bash
tau [ options ] [ <specification file> ]
tau [ options ] gen|codegen|compile [ command options ] <specification file>
tau import-tlsf <spec.tlsf> [ -o, --output <spec.tau> ]
```

where `[ options ]` are the global options and `[ <specification file> ]` is
the path to a file containing the Tau specification you want to run. A global
option comes before the command: `tau -S debug compile spec.tau`, not
`tau compile -S debug spec.tau`. Use `-` to
read the specification from standard input. If you omit the file, the Tau REPL
will be started. A word that is neither an option nor a file is refused, and
`tau <command> -h` lists the options of a command.

The general options are the following:

| Option             | Description                                             |
|--------------------|---------------------------------------------------------|
| -h, --help         | detailed information about options                      |
| -l, --license      | show the license                                        |
| -v, --version      | show the version of the executable                      |
| -V, --charvar      | char-as-variable short form (enabled by default)        |
| -B, --preprocessing | no effect (off by default) |
| -K, --ba-component-factoring | decide tau-algebra constants per support component (enabled by default) |
| -S, --severity     | severity level (trace/debug/info/warning/error); default `info` |
| -I, --indenting    | indent formulas in output                               |
| --print-types      | print the type of every variable and constant that is not `tau`, so that the printed text reads back with the types it has (off by default) |
| -H, --highlighting | syntax highlighting                                     |
| -b, --benchmarks   | print timings (enabled by default)                      |
| -q, --quit         | with a specification file, end the run at a step that reads no input instead of asking whether to go on |

`-e` takes the whole input: `tau -e 'sat T. sat F'` runs both commands, a
second `-e` is refused with exit code 1, and a command that ends too early
(`tau -e 'sat (('`) is a syntax error like any other. Without
`--error-quits`, `tau -e` exits with code 0 whatever its commands answer. It gives no value of a
console input either: a `run` that waits for one is an error, so read such a
stream from a file, or run the specification as a file or in the REPL.

Whereas the REPL specific options are:

| Options            | Description                                            |
|--------------------|--------------------------------------------------------|
| -e, --evaluate     | REPL commands to evaluate, `.`-separated; given once   |
| -s, --status       | display status (enabled by default)                    |
| -c, --color        | use colors (enabled by default in the interactive REPL only: a spec file, `-e`, `gen` and `compile` print plain text) |
| --error-quits      | quit at the first line that fails, with exit code 1    |
| -X, --legacy-repl  | use the legacy terminal REPL instead of the FTXUI one  |
| -x, --experimental | print the experimental-features warning at start; no feature depends on it at present |
| -d, --debug        | debug mode (on by default in devel and debug builds, unavailable without `DEBUG`) |

and the options of the engine: its limits, which bound its iterative
searches, and its switches. The table names each default;
`0` means unlimited for every cap except where the table says otherwise
(`--ba-decision-pins` and `--compile-max-table-edges`
read it as none, `--spec-size-warn` as off, `--ltl-self-check-steps` as no
check, and `--ltl-max-game-aps` as 30); and the two gc knobs keep their
tuned defaults. Each is also a REPL option of the same name (see [REPL options](#repl-options))
and reads its variable `TAU_<NAME>` at start (see
[Options and the environment](#options-and-the-environment)). The flag wins
over the variable:

| Option                        | Description                                                                            |
|-------------------------------|----------------------------------------------------------------------------------------|
| -w, --spec-size-warn          | warn when an updated specification exceeds this many characters (default 0; 0 = off) |
|     --revision-by-rule        | an update takes the place of the rules of the outputs it speaks of, and the rules of the others hold on, in a specification that defines its outputs one after the other (off by default) |
|     --revision-history-steps  | played steps kept for revisions (default 32, 0 keeps all). An update that depends on an older value is refused |
| -Z, --pwr-semantic            | DEPRECATED, no effect: the default fast-mode pointwise revision revises (off by default) |
| -t, --step-definitional-propagation | propagate the constants a step formula determines before its paths are enumerated, one path instead of 2^k for k guards reading them (on by default) |
| -p, --block-max-splits        | no effect (default 0) |
| -r, --block-max-rounds        | no effect (default 0) |
| -N, --ba-decision-pins        | decided tau-algebra rows whose key tree is kept alive across the step sweep (default 4096; 0 = none) |
| -Q, --cqe-max-clauses         | no effect (default 0) |
| -g, --lgrs-max-vars           | hand a pure-equality bitvector system with more distinct variables than this to the solver instead of squeezing it per width and computing a ground solution algebraically, whose Boole expansion is exponential in them (default 8; 0 = unlimited) |
| -z, --block-squeeze-cap       | no effect (default 64) |
| -P, --max-def-passes          | no effect: time-limit and memory-limit bound definition expansion (default 0) |
| -E, --max-enum-steps          | no effect: time-limit and memory-limit bound the enumeration of recurrence relations (default 0) |
| -M, --max-probe-steps         | no effect (default 0) |
| -R, --max-rewrite-rounds      | no effect: time-limit and memory-limit bound rewriting (default 0) |
| -G, --gc-min-size             | tree-node count floor before gc may trigger (default 256)       |
| -W, --gc-growth-factor        | gc triggers when node count grows by this factor since last sweep (default 1.5; <= 0 disables the growth-triggered sweeps) |
| -j, --max-consistency-subsets | no effect (default 0) |
| -n, --max-cover-products      | no effect (default 0) |
|     --normalize-timeout       | seconds one quantifier elimination may take, whoever asks for it (a normalization, `qelim`, the API); a quantifier a normalization is left with then makes the command answer UNKNOWN, naming the limit (default 0; 0 = no limit) |
| -A, --cache-bound             | bound the synthesis caches and the verdict memos keyed on a start time, FIFO eviction (default 4096; 0 = unbounded) |
|     --time-limit              | seconds a command may take; past them it answers `time limit reached` (default 0 = no limit) |
|     --update-time-limit       | seconds an update of a run may take; one that takes longer is refused, and the run goes on (default 0 = no limit) |
|     --memory-limit            | megabytes a command may add to what tau holds, the programs it starts counted whole; past them it answers `memory limit reached` (default 0 = no limit) |
| -L, --ltl-alg                 | deprecated, `A`, `B` and `D` have no effect (default `auto`) |
| -D, --ltl-refinement-rounds   | no effect (default 0) |
|     --ltl-self-check-steps    | steps of the run of the program that checks a realizable or satisfiable verdict; a violated clause, a step without a solution, or run answering that there is no program is an internal error; where the program cannot be built for another reason, or the formula looks back as many steps or more, the verdict stands unchecked, with a warning (default 0 = no check; the tests run with 64) |
|     --ltl-strategy-max-states | most states of a strategy; above it ltlsynt is asked again with --simplify=bwoa-sat, and a strategy still above it is used, with a warning (default 0; 0 = no bound) |
|     --ltl-max-game-aps        | no effect: the product game it capped is removed (default 30; at most 30, 0 = 30) |
|     --ltl-fixed-step-split-max-bits | over finite traces only: widest bitvector whose later fixed step, compared with step t inside since or trigger, is split into its values; a wider one, and any other type, reads a held copy there, as every fixed step does over infinite traces (default 2; 0 = never split, at most 16) |
|     --ltl-compositional       | decide and run the parts of a conjunction that share no output each for itself (default off) |
|     --overflow-warnings       | under `overflow on`, warn after a realizability check where a run reaches an operation without an exact value: a division by 0, the least `int[n]` divided by -1, and with bv-widening a subtraction below 0 or a shift that loses bits (default on) |
| -O, --ltl-window-max-paths    | no effect (default 0) |
|     --program-set-max-disjuncts | most intersections a union is distributed into, each decided by itself (default 64; 0 = never split), see [Program-level combination of specifications](#program-level-combination-of-specifications) |
|     --ltl-max-observations    | no effect (default 0) |
|     --ltl-mealy-max-states    | no effect: the Mealy view of a program's strategy is not bounded (default 0) |
|     --ltl-mealy-max-edges     | no effect: the Mealy view of a program's strategy is not bounded (default 0) |
|     --ltl-witness             | on UNREALIZABLE, print the environment's winning strategy (HOA) to stderr |
|     --ltl-export-strategy     | print the winning strategy to stderr: `hoa` or `dot` (empty = off) |
|     --ltl-export-strategy-file | also write the winning strategy (HOA) to this file (empty = off) |
|     --phi-delta-crosscheck    | no effect: the closed form of Phi_Delta it compared against the solver is removed |
|     --spot-bin                | directory searched for ltlsynt, autfilt, ltlfilt and ltl2tgba before PATH (empty = off)|
|     --ltl-minimize-strategy   | merge the bisimilar states of each strategy ltlsynt returns |
|     --ltl-verify-strategy     | check each strategy against its formula, and ask the other constructions of ltlsynt when it does not satisfy it (default: false) |
|     --ltl-simplification      | `ltlsynt --simplify`: `no`, `bisim`, `bwoa`, `sat`, `bisim-sat` or `bwoa-sat`; `none` means `no` (empty = the ltlsynt default) |
|     --ltl-synth-algo          | `ltlsynt --algo` of a verdict: `ds`, `ps`, `lar`, `lar.old` or `acd` (`sd` is asked as `acd`); the data game tries it first (empty = the ltlsynt default) |
|     --ltl-decompose           | `ltlsynt --decompose` of a verdict: `yes` or `no` (empty = the ltlsynt default) |
|     --ltl-semantics           | read a temporal formula over infinite traces or over the finite traces of LTLf, whose end the system chooses: infinite or finite (default infinite) |
|     --ltl-propositions        | what one proposition of an LTL skeleton stands for: a comparison over a stream, a data subformula, or a data subformula split into its comparisons when another proposition holds one of them: atoms, subformulas or hybrid (default hybrid) |
|     --ltl-safety-route        | how sat decides a safety formula: path by path by the direct fixpoint route, or by the game of ltlsynt: fixpoints or game (default fixpoints) |
|     --ltl-fixpoint-route      | try the direct game first to decide and run a temporal formula where supported, even without ltlsynt (default true). Off tries the LTL pipeline first |
|     --program-set-route       | how an expression over values of type tau is found empty or not: by one specification with hidden streams, by a game on the runs of its specifications, or by both, a difference being an error: streams, runs or both (default streams) |
|     --ltl-falling-quantity    | end the game of a quantity that only falls or only grows in one step instead of one for each of its values (off by default) |
|     --output-prefer           | soft output preferences of each step, `stream=value` or `stream=prev`, comma separated, first strongest (empty = none) |
|     --compile-max-table-edges | usual edge limit for an embedded table (default 400, 0 disables tables). A positive limit permits a larger table when `run` builds no program. |
|     --compile-build-timeout   | no effect: the cmake build of `tau compile` is stopped only by the time or memory limit of the command (default 0) |
|     --bf-dependence-max-nodes | cap the BDD nodes built to tell whether a Boolean function depends on a variable (default 65536; 0 = unlimited) |
|     --log-max-nodes           | most nodes of a formula a debug or trace line prints; a larger one prints as its size (default 10000; 0 = unlimited) |
|     --lean-decide-crosscheck  | re-decide the lean constant tests through the full normalization and report a disagreement |

Each algebra in the selected pack can add command-line options.
Prefix the names in [REPL options](#repl-options) with `--`, as in
`--bv-bitblast-max-width 16`. Tau refuses options of an algebra absent
from the pack. For the corresponding `TAU_BV_<OPTION>` variables,
see [Options and the environment](#options-and-the-environment).

## `tau gen` (`tau codegen`) and `tau compile` — synthesis-to-executable compiler

```bash
tau gen <spec.tau>... [ -o, --output-dir <dir> ] [ --aiger | --machine ]
tau codegen <spec.tau>... [ -o, --output-dir <dir> ] [ --aiger | --machine ]
tau compile <spec.tau> [ -o, --output <exe> ] [ -c, --cxx <c++ compiler> ] [ --preset <name> ] [ --sdk-dir <dir> ] [ -D, --define NAME=VALUE ]... [ -G, --generator <generator> ] [ --machine ]
```

`tau gen` (also spelled `tau codegen`) parses each spec file, prepares its
execution exactly as the interpreter does, and emits `<spec.tau>.build/` (a
`main.cpp` driving the strategy plus a `CMakeLists.txt` that finds the tau SDK
and links `TAU::TAU`, one preset per platform in `CMakePresets.json`, the
`platforms.json` and the two toolchain files of `cmake/toolchains/` that it
names, and a `.tau-artifact` marker).  A spec file may be `-`
(stdin, once per list).  It emits `a.build/`.  `-o` (`--output-dir`) names one output
directory.  It is an error with several spec files, and it refuses a
directory that is not empty and that `tau gen` did not write.  `--aiger` and `--machine` are
described in [Generate and compile a
spec](#generate-and-compile-a-spec-tau-gen-tau-codegen-tau-compile).  `tau compile` runs `gen`.
Then the SDK script `cmake/tau-compile.cmake` configures and builds the project
for this machine by default, or for the `--preset` platform, and copies the
program to `-o <exe>` (`--output`)
(default: the spec path without its extension, or `a.out` / `a.exe` for
Windows for stdin; a program for Windows named without an extension gets
`.exe`).  An output path that is the spec file, or the file standard input reads, is refused.  `tau compile -` writes the artifact to `a.build/`.  `--preset`
names a platform or a `./dev preset` name.  `-D` and `-G` reach the emitted
project configure.  The program behaves like `tau <spec.tau>`: it reads inputs,
prints outputs, and exits when its input closes; its `--print-spec` prints the
spec it embeds.  `tau compile` exits with code `0` on success and `1`
on every failure, with the reason in the error message (see
[Generate and compile a
spec](#generate-and-compile-a-spec-tau-gen-tau-codegen-tau-compile)).
A program with an embedded table can run without further synthesis.
A specification that reads `this` or writes `u` of type tau gets no table: the
program runs the embedded specification.
The usual table limit is 400 edges. If only the verdict game supplies a
machine, a positive limit permits that machine at any size. Zero disables tables.
A nonempty `TAU_OUTPUT_PREFER` switches even a table program to running the
embedded specification. This can require `ltlsynt` or fail if `run` cannot
build a program.

A table picks each step's outputs from the edge taken at that step.
It plays the strategy of the
abstraction only when every claim an edge makes about the outputs can be met
at that step whatever the inputs and the earlier values are, and the parts of
the spec all start at the same step. A choice now can matter later. For
example, `always ([t > 0] -> (o2[t]:bv[1] = o1[t-1]:bv[1] && o3[t]:bv[1] = o2[t-1]:bv[1] && o3[t-1]:bv[1] = 0))`
requires `o1[0] = 0`. When
the edge check fails, the table uses the Mealy machine of the winning
strategy of the data game on the skeleton.
`playable_table_solution` returns the strategy a table plays. When the data
game has no such machine, these functions return an error saying why, and
the spec is executed by `run` (or `tau compile`). `emit_program` also refuses
a Mealy machine of the data game that reads values before step 0, and an
output solved at each step, which its standalone class cannot carry; drive
such a strategy through the table step provider.

## `tau import-tlsf` — TLSF to Tau

```bash
tau import-tlsf <spec.tlsf> [ -o, --output <spec.tau> ]
```

`tau import-tlsf` writes the Tau specification of a TLSF basic file (the
SYNTCOMP format, without parameters) to stdout, or to the `-o` path. Each
input and output becomes a `bv[1]` console stream of the same name, a
proposition `a` the atom `a[t]:bv[1] = 1` (`a[0]` outside a temporal
operator, where each largest formula of such fixed steps is written under
`always`, which says the same of a formula with one value for the whole run)
and `X φ` the formula read one step later. The sections combine as
the Mealy semantics of TLSF says,
`INITIALLY -> (PRESET && ((G REQUIRE) -> (ASSUME -> ((G ASSERT) && GUARANTEE))))`,
with an empty section left out. Strict and Moore semantics are refused, and so is a `TARGET` other than Mealy. The
result can be decided with `realizable` or given to `tau gen --aiger`. As in
SyFCo, a name is read whole, so `grantRead` is a signal, and an
operator letter `U`, `R` or `W` that touches a name on one side only, as in
`aU b` or `a Ub`, is refused with its line and column. TLSF basic asks for
parentheses around each binary operator. Where they are left out and the
order of TLSF, in which `U`, `R` and `W` bind weaker than any other operator
and `->` and `<->` bind alike, groups the formula otherwise than the usual
order of temporal logic, the file is refused with its line: `i -> o U i` is
`(i -> o) U i` in TLSF, which no program satisfies, while `i -> (o U i)` has
one. A signal
named like a Tau operator or constant, or like the special streams `u` and
`this`, is refused, naming it, and so is one that starts
with `G`, `F`, `O` or `H`, or with the word `always`, `sometimes`,
`once` or `historically`, before more of its name, since Tau reads `Go[t]` as
`G o[t]` and `oncereq[t]` as `once req[t]`, one named like a stream Tau keeps for its own (`w_a`), and one declared both as an input and as
an output.
Each error starts with the line of the file it is about, and names an
unknown section, a signal or formula without its `;`, and an undeclared
signal (`line 10: unknown section MYSTERY: ...`); any other syntax error
gives its line, column and the character found there. A formula nested so
deeply that its parse tree has more levels than the stack that reads it
holds is refused at the line where its nesting passes that limit (`line 10:
the TLSF file is too deep to be read: ...`, which names the limit), as Tau
refuses such an input of its own (see
[Known LTL limitations](#known-ltl-limitations)). The limit follows the
stack the reading thread has left: `tau import-tlsf` reads on a stack of
1 GiB, where it is about 1.3 million levels, and it is never below 10000.
A `!(...)` level of a TLSF formula passes through each precedence level of
the grammar, so on a stack of 8 MiB the limit is reached at roughly a
thousand nested `!(`.

## When to use which

| Situation                                               | Use         |
|---------------------------------------------------------|-------------|
| Interactive spec authoring / debugging                  | `tau` REPL  |
| One-off running of a spec against inputs                | `tau`       |
| Checking satisfiability / realizability of a spec       | `tau`       |
| Inspecting or editing the generated C++ project         | `tau gen` / `tau codegen` |
| Deploying a realized spec as one binary                 | `tau compile` |
| Integrating the synthesized behaviour into a C++ project | the `cpp_codegen.h` library API (`emit_program`) |
| Specs with data atoms requiring runtime witness search  | both: the compiled program solves witnesses per step through libTAU, as the interpreter does |

# **The Tau REPL**

The Tau REPL is a command line application that allows you to interact with the Tau
Language. It is a simple and easy to use tool that enables you to write and
execute Tau specifications on the fly.

By default the REPL is a line editor built on
[FTXUI](https://github.com/ArthurSonzogni/FTXUI) that draws in the terminal's
output. Pass `-X` (`--legacy-repl`) for the plain line-oriented REPL,
which is also what you get if the project was configured with
`-DTAU_DONT_USE_FTXUI=ON`, and what the WebAssembly CLI uses for a piped
input. A session typed at a terminal keeps its command history in
`.tau_history` in the current directory, the newest 1000 entries, in both
REPLs; a piped input neither reads nor grows it.

## **Basic REPL commands**

An input may span several lines. While it is incomplete, each further line
starts with the continuation prompt `...>`, aligned with the end of the
`tau>` prompt, with or without `--error-quits`: `test(n) := (n=0) -> 1`
followed by `= n` defines `test(n) := (n = 0 -> 1 = n).` A command that a piped
input leaves incomplete at its end is a syntax error like any other. So is one
before a line that cannot continue it, which is then a command of its own.

An input may hold several commands, separated by `.` with a space before
or after it, as in `f(x) := x. g(y) := y.`. A `.` with no space on either
side separates nothing: before a letter it is the `.` of a member path
(`x.a`), so `f(x:P) := x.a = x.b` is one definition, and `sat x = 0.q`
does not parse. The same holds for the definitions written in the
specification of a command such as `sat` or `run`:
`sat f(x:P) := x.a = x.b. f(y:P)` defines `f` by the equation. A
specification given to the API or read from a file still takes any `.`
after a definition as its end. The commands run one by one,
each read and typed as if it stood on a line of its own, except that a stream
keeps the type a command gave it to the end of the line. A later command
knows the definitions, streams and history entries of the earlier ones. It
takes no type from a variable of another command: after
`normalize x:bv[3] = 1.` the command `normalize x:bv[8] = 1` types its own `x`.
A stream is no such variable, so `sat G o[t]:bv[1] = 0. sat G (o[t] != 0 && o[t] != 1)` answers `F`
to the second command, and on a line of its own that command answers `T`.

The Tau REPL provides a set of basic commands that allow you to obtain help,
version information, exit the REPL and clear the screen. The syntax of
the commands is the following:

* `help|h [<command>]`: shows a general help message or the help message of a
specific command.

* `help|h example[s]`: shows examples of the Tau language syntax.

* `version|v`: shows the version of tau, the commit it was built from and the
algebras of its pack, as `tau --version` does.

* `quit|q`: exits the Tau REPL.

* `clear|c`: clears the screen.

* `whatis <tau|term|repl_history>`: shows the inferred type of an expression.
* `explicit <tau|repl_history>` writes out the old starts of statements
  on infinite traces. Use `explicit_valid` for a formula given to `valid`.
  On finite traces both write out the effect of missing reads. See
  [Reads before step 0](#reads-before-step-0-and-the-explicit-command).

* `reset`: returns the session to the state it started in. It stops a run in
  progress, clears the history, the definitions, the input/output streams and
  the caches, and frees the memory nothing uses any more. The arithmetic returns
  to `overflow on` and `rounding even`. Options keep their values.

* `overflow on|off`: selects the bitvector arithmetic of what follows, until
  the next `overflow` directive: `on` wraps at the declared width (the
  default), `off` types widths (see [Typed widths](#typed-widths-overflow-off)).

* `rounding even|away|up|down|zero`: selects the [rounding](#floating-point) of
  floating-point arithmetic, `even` by default.

## **REPL options**

The REPL reads and writes the options of the options repository by name. An
option has the name of its command line option, without the dashes in front
(see [Options and the environment](#options-and-the-environment)). These
commands use the name:

* `get`: shows every session option and its value.

* `get <option>`: shows the value of one option.

* `set <option> [=] <value>`: sets an option to a value. A flag takes `on` or
`off` (also `true`/`false`, `t`/`f`, `yes`/`no`, `y`/`n`, `1`/`0`, in any
case). A count takes a number. A text takes letters, digits and `. - _ : /`,
or, in double quotes, any printable characters and the escapes of a
[file name](#streams). A period with no space around it is part of the text
(`set ltl-synth-algo lar.old`); one with a space after it ends the command.

* `enable <option>`: sets a flag to on.

* `disable <option>`: sets a flag to off.

* `toggle <option>`: switches a flag between on and off.

`get` shows a flag as `true` or `false`. An unknown name is an error
(`Unknown option`), followed by the names like it. `enable`, `disable` and `toggle` refuse an option that is
not a flag. The session options are the options of the engine, of the output
and of the algebras in the pack. The options of the command line alone, such
as `help`, `evaluate` and `output-dir`, are not in the list of `get`.
`get <option>` still reads them (`help`, `version`, `license`, `evaluate`,
`quit`, `legacy-repl`, `experimental`, `aiger`, `machine`, `output`,
`output-dir`, `cxx`, `sdk-dir`, `preset`, `define` and `generator`), and `set`,
`enable`, `disable` and `toggle` refuse them, since tau reads them only when it
starts: `set quit true` answers `this option is read only when tau starts: give
it on the command line (name=quit)`.

The flags and the words:

* `color`: Can be on/off. Controls usage of terminal colors in the output.
It is on by default in the interactive REPL and off everywhere else: a spec
file, `-e`, `gen`, `compile`, the C++ API and the bindings print plain text.
A REPL whose output is not a terminal (a pipe or a file) prints plain text
too. `--color`, `-c` or `TAU_COLOR` given explicitly decides in every mode of
`tau`, so
`tau --color false` starts a REPL without colors, `TAU_COLOR=true tau -e '...'`
and `tau -e '...' --color true` color a scripted run.

* `status`: Can be on/off. Controls status visibility in the prompt. It is on
by default.

* `error-quits`: Can be on/off. When on, a line whose command fails ends the
REPL, and `tau -e` exits with code 1. It is off by default.

* `severity`: `trace`, `debug`, `info`, `warning` or `error`. The value sets how much
information the REPL gives. It is `info` by default, and `debug` in a build
with `DEBUG`. In every build, `set severity debug` prints one line for each
choice of decision or elimination method.

* `highlighting`: Can be on/off. Controls highlighting in the output of
commands. Its colors are fixed by the first formula tau prints: when `color`
is off then, highlighting adds no color afterwards, and when `color` is on
then, it keeps its colors after `set color off`. It is off by default.

* `indenting`: Can be on/off. Controls indentation in the output of commands.
It is off by default.

* `print-types`: Can be on/off. When on, every variable and constant whose
type is not `tau` is printed with its type (`x:bv[8]^y:bv[8]`), as unsat
cores always are. It is off by default; off, a result the REPL prints (a
history entry, a subformula) still prints the type of the first free
variable that is not `tau` of each atom, and of a term printed whole, whose
text carries no type otherwise (`x:bv[8]^y`), so the text reads back with
that type.

* `charvar`: Can be on/off. Controls usage of character variables in the
REPL. It is on by default.

* `preprocessing` is off by default. It is kept for compatibility and has no effect.

* `ba-component-factoring`: Can be on/off. Controls support-component
factoring of the tau-algebra constant tests: a constant whose clauses share no
variables and refer to no absolute time is decided per component, each
decision kept across steps, instead of as a whole. It is on by default.

* `pwr-semantic`: Can be on/off. **Deprecated** and without effect: the
semantic revision it enabled is removed, and the default fast-mode pointwise
revision revises. Setting it on prints a one-time warning. It is off by
default.

* `step-definitional-propagation`: Can be on/off. Before the paths of a step
are enumerated, normalizes the step formula once, substitutes every top-level
`o = c` with `c` a constant and repeats until no new constant appears. It
carries the values into the solution. A guard that reads a value the same step
computes then folds instead of forking the enumeration, so a step with `k`
such guards solves one path instead of up to `2^k`. The solution set does not
change. It is on by default.

* `benchmarks`: Can be on/off. Controls printing of timing benchmarks after
each command. It is on by default.

* `debug`: Can be on/off. Controls debug mode. Only a build with `DEBUG` has
it, and there it is on by default.

* `ltl-alg`: deprecated. `auto` by default. The word is read in any case,
and an empty text is `auto`. `A`, `B` and `D` are accepted, print a
one-time warning and have no effect: the default routing decides.

Use `set <option> <n>` for a count. Tau refuses a number outside the
range of the count. Within that range, `time-limit` and `memory-limit`
cap a larger value at their ceiling,
`ltl-fixed-step-split-max-bits` refuses a value above 16,
and `ltl-max-game-aps`, `qlt-t3-cap` and `bv-defelim-max-atoms` one above
30. A zero count usually removes the limit. In particular,
`revision-history-steps` then keeps every step. Zero disables
`spec-size-warn`, `ba-decision-pins` and `ltl-self-check-steps`.
Setting `compile-max-table-edges` to zero disables tables.
For `program-set-max-disjuncts` see
[Program-level combination of specifications](#program-level-combination-of-specifications).
Zero sets no floor for `gc-min-size` and means 30 for `ltl-max-game-aps`,
`qlt-t3-cap` and `bv-defelim-max-atoms`, and 65535 for `bv-max-width`.
`gc-growth-factor` takes a decimal,
and a value at or below `0` disables the growth-triggered sweeps. Each count
reads its variable `TAU_<NAME>` at start. `get` shows the stored value,
including for options kept for compatibility.

* `block-max-splits`, `block-max-rounds` and `cqe-max-clauses` are kept
  for compatibility. They default to 0 and have no effect.

* `ba-decision-pins`: how many decided tau-algebra rows keep their key tree
alive across the step sweep of the interpreter, oldest released first. 4096 by
default. `0` disables the pinning (a raw count, not "unlimited"), and `get`
shows it as `none`.

* `lgrs-max-vars`: above this many distinct variables, a partition of pure
bitvector equalities goes to the solver. It is not squeezed per width and
given a ground solution algebraically, by a Boole expansion that is
exponential in the variables. `var = constant` conjuncts are read off before
the count. 8 by default.

* `block-squeeze-cap` is kept for compatibility. It defaults to 64 and has no effect.

* `max-def-passes`: no effect. Definition expansion has no cap of its own:
`time-limit` and `memory-limit` bound it. 0 by default.

* `max-enum-steps`: no effect. The enumeration of recurrence relations has no
cap of its own: `time-limit` and `memory-limit` bound it. 0 by default.

* `max-probe-steps`: no effect. A recurrence reference that no definition
matches for the types of its arguments is found by applying each definition
once, which always ends. 0 by default.

* `max-rewrite-rounds`: no effect. Rewriting to a fixpoint has no cap of its
own: `time-limit` and `memory-limit` bound it. 0 by default.

* `gc-min-size`: tree-node count floor before the gc of the interpreter can
start. 256 by default.

* `gc-growth-factor`: gc growth-factor trigger. It takes decimals such as
`1.5`. 1.5 by default. A value at or below 0 disables the growth-triggered
sweeps. A store that takes three quarters of `memory-limit` still sweeps.

* `spec-size-warn`: warn when an updated specification exceeds this many
printed characters. 0 (off) by default.

* `revision-by-rule`: Can be on/off. A revision keeps the rules of a specification one by
one, where it defines its outputs one after the other (see
[Pointwise revision details](#pointwise-revision-details)). It is
off by default.

* `revision-history-steps` sets how many played steps a run keeps for
  [revisions](#pointwise-revision-details). The default is 32. Use 0 to keep
  all steps. An update is refused if it depends on an older step. Raising
  the limit cannot restore discarded steps. The run carries the values
  of its own past operators forward.

* `output-prefer`: soft preferences on the outputs of each step, as
`stream=value` entries separated by commas, the first the strongest. A value
is written as in an input file (commas inside brackets, braces,
parentheses or double quotes do not separate entries), and `prev` asks for the value
the stream took at the step before. A step keeps all of them when it can, otherwise each one
in order that still leaves a move. Preferences choose among moves that keep
the specification. Generated programs read `TAU_OUTPUT_PREFER` at startup.
A nonempty value selects the embedded specification even when a table is
available, with the requirements of `run`. An entry without `=`, a name that
is not an identifier, or an empty value
is an error; a value the stream's type does not parse is an error of the run.
In the REPL the value needs double quotes:
`set output-prefer "o1=1,o2=prev"`. Empty by default.

* `max-consistency-subsets` is kept for compatibility. It defaults to 0 and has no effect.

* `max-cover-products` is kept for compatibility. It defaults to 0 and has no effect.

* `cache-bound`: bound on the string-keyed synthesis caches and on the
verdict memos keyed on a start time, which the updates of a running
specification keep adding, with FIFO eviction. 4096 by default.
0 = unbounded.

* `normalize-timeout`: seconds one quantifier elimination may take, whoever
asks for it: a normalization, `qelim` or the API. Past it the elimination
stops with the formula it has reached. When the formula of a normalization
still holds a quantifier, the command answers UNKNOWN, naming the limit;
`qelim` and the API return the formula with a warning. 0 by default, 0 = no
limit.

* `time-limit`: seconds a command may take; past them it answers `time limit
reached` (see [Time and memory limits](#time-and-memory-limits)). 0 by
default, no limit.

* `update-time-limit`: seconds an update of a run may take; one that takes
longer is refused, and the run goes on under its rules (see [Pointwise
revision](#pointwise-revision)). 0 by default, no limit.

* `memory-limit`: megabytes a command may add to what tau holds, the
programs it starts counted whole, the interned tree store included; past
them it answers `memory limit reached`. 0 by default, no limit.

* `ltl-refinement-rounds` is kept for compatibility. It defaults to 0 and has no effect.

* `ltl-self-check-steps` sets the number of steps to play after a positive
realizability verdict. The default, 0, turns the check off. It applies to
infinite traces when the formula reads a stream or calls a definition.
The check plays the program on inputs generated from a fixed
seed. Inputs include 0 and 1 and, for the atomless types `sbf`, `qint`,
`hsb` and `tau`, values strictly between them. Each top-level clause
is read from step 0 (see [Lookback initialization](#lookback-initialization)).
A clause can be violated, kept or open. An open clause
counts as kept: an `always` it does not break, a `sometimes` it does not
meet, and a comparison that reads a step after the last one or before
step 0 (`o1[t+1]` at the last step), or whose truth on the values of the
run the solver does not decide, or changes with an uninterpreted constant the
run gave no value, unless the rest of the clause decides it.
Three findings make the answer an internal error, in which Tau contradicts
itself and asks for a bug report: a violated clause, which no correct
strategy produces ("the program of that verdict violates the
specification when run"); a step that no value of the outputs keeps ("could not
run step N: <reason>"); and `run` answering that the specification has no
program ("could not be built: <reason>"). Nothing else contradicts the
verdict. A time or memory limit met during the check gives that limit's own
error; the time limit of an nlang request (`nlang-http-timeout`) is one. When
`run` leaves open whether a program exists, or needs a program or a setting
that is missing (`ltlsynt`, the key of the nlang oracle), the verdict stands,
and a warning says that it was not checked, or on which steps it was, and why.
A verdict decided part by part, on the parts of a conjunction that share no
output (see [Compositional synthesis](#compositional-synthesis)), whose whole
program `run` refuses as unsupported (a part decided by the Tau fixpoints played
inside the game of another part, or a game whose strategy fails
`ltl-verify-strategy` with every construction of ltlsynt, see
[Strategy verification](#strategy-verification)), is checked on a run of the
program of each part, and a warning says that `run` refuses the program of the
whole.
The decision runs first. Only then does the check ask for a program as `run`
does. Tau skips the check with a warning for a fixed read before step 0
in a `tau` constant, for a compiled set of programs that reads `this`, and
for a maximum lookback at least as large as the number of steps. In the
last case, increase `ltl-self-check-steps` above that lookback. A set of
programs that the game on its runs decides (`program-set-route`) is not
checked either, and no warning says so.

* `ltl-strategy-max-states`: the most states a strategy of `ltlsynt` should
keep, after `ltl-minimize-strategy`. A larger strategy is asked again with
`--simplify=bwoa-sat`, and the smaller is kept; one still above the bound is
used, with a warning. The verdict never depends on it. 0 by default, no bound.
* `ltl-max-game-aps`: no effect; the product game it capped is removed. It
stays settable: 30 by default, which is also the most: a larger value is
refused, and 0 is read as 30.
* `ltl-fixed-step-split-max-bits`: over finite traces only, the widest
bitvector whose later fixed step, compared with step `t` inside `S` or `T`,
is split into its values, one case per value; a wider one, or one of any
other type, reads a held copy there. Over infinite traces such a fixed step
always reads a held copy, and the option has no effect. 2 by default, 0 never splits, and a value above 16
is refused.
* `ltl-compositional`: Can be on/off. Decides and runs the parts of a
conjunction that share no output each for itself (see
[Compositional synthesis](#compositional-synthesis)). Off by default.

* `overflow-warnings`: Can be on/off. Under `overflow on`, warns after a realizability check where
a run reaches an operation without an exact value: a division by 0, the least number of
an `int[n]` divided by -1, and with `bv-widening` a subtraction below 0 or a shift that loses bits. On by default.

* `ltl-window-max-paths` is kept for compatibility. It defaults to 0 and has no effect.

* `ltl-max-observations` is kept for compatibility. It defaults to 0 and has no effect.

* `program-set-max-disjuncts` (64 by default, 0 = never split) bounds the distribution of a union.
See [Program-level combination of specifications](#program-level-combination-of-specifications).

* `ltl-mealy-max-states`, `ltl-mealy-max-edges`: no effect. The Mealy view of
the strategy `tau gen` / `tau compile` build a program from is not bounded, and
only the `time-limit` or `memory-limit` stops it; a `run` plays its view within
4096 states and 65536 edges, and the moves directly past them. 0 by default.

* `ltl-witness`, `ltl-export-strategy`, `ltl-export-strategy-file`,
`spot-bin`: the LTL synthesis outputs and the Spot directory, as in the
table of LTL synthesis options. Off or empty by default.

* `ltl-semantics`, `ltl-minimize-strategy`, `ltl-verify-strategy`,
`ltl-simplification`, `ltl-synth-algo`, `ltl-decompose`: how a temporal
formula is read and how `ltlsynt` builds a strategy, as in the table of
[LTL synthesis options](#synthesis-algorithms). `infinite`, off, off and the
ltlsynt defaults by default.

* `ltl-propositions`: `atoms`, `subformulas` or `hybrid`, what one
proposition of an LTL skeleton stands for (see
[Realizability algorithm](#realizability-algorithm)). `hybrid` by default.
The same option is `--ltl-propositions`, `TAU_LTL_PROPOSITIONS`,
`api::set_ltl_propositions` / `api::get_ltl_propositions` and
`set_ltl_propositions` / `get_ltl_propositions` in the Python binding.
* `ltl-safety-route`: `fixpoints` or `game`, how `sat` decides a formula
the safety pipeline can take, where `ltl-fixpoint-route` leaves it: path by
path by the game of the direct fixpoint reduction, or by the game of ltlsynt, as
every other temporal formula. `fixpoints` by default. The same option is
`--ltl-safety-route` and `TAU_LTL_SAFETY_ROUTE`.
* `ltl-fixpoint-route` selects the direct game first where available.
It can decide and run a formula without `ltlsynt`. Off, Tau tries the
LTL pipeline first. On by default (see [Direct fixpoint route](#direct-fixpoint-route)). The same
option is `--ltl-fixpoint-route` and `TAU_LTL_FIXPOINT_ROUTE`.
* `program-set-route`: `streams`, `runs` or `both`, how an expression over
values of type `tau` is found empty or not. `streams` by default. The same
option is `--program-set-route` and `TAU_PROGRAM_SET_ROUTE`.
* `ltl-falling-quantity`: whether the game of a quantity that only falls or only
grows, such as `o1[t] < o1[t-1]`, ends in one step instead of one for each of its
values. Off by default. The same option is `--ltl-falling-quantity` and
`TAU_LTL_FALLING_QUANTITY`.

* `lean-decide-crosscheck`: the diagnostic flag of
[Options and the environment](#options-and-the-environment). Off by
default. `phi-delta-crosscheck` is retired and has no effect.

* `compile-max-table-edges`: the edges of a Mealy view `tau gen` /
`tau compile` carries as a table. 400 by default. A larger strategy is
usually solved as the program runs. If `run` builds no program, any
positive limit permits a larger machine from the game that gave the
verdict. Zero never carries a table.

* `compile-build-timeout`: no effect. The cmake build of `tau compile` has no
timeout of its own: only the `time-limit` or `memory-limit` of the command
stops it. 0 by default.

* `bf-dependence-max-nodes`: cap on the BDD nodes the syntactic variable
simplification builds to tell whether a Boolean function depends on a
variable. 65536 by default. 0 = unlimited. Past it the question stays open,
and the variable goes to the slower simplifications.

* `log-max-nodes`: most nodes of a formula a debug or trace line prints,
counting a shared subterm once per occurrence. 10000 by default. 0 =
unlimited. A larger formula prints as `<formula of more than N nodes>`, so a
log line over a blasted formula, whose shared subterms unfold exponentially,
stays fast.

Changing a setting that affects a decision can clear cached verdicts.
For example, the next `sat` or `realizable` uses the new solver budget.
Changing `ltl-refinement-rounds` preserves those verdicts.

Each Boolean algebra in the pack can declare options of its own, named
`<ba>-<option>` (`ba-<option>` for the tau algebra, whose options are listed
above). They exist when that BA is part of the build, and
`set`/`get`/`enable`/`disable`/`toggle` take them like every other option.
The options of `qlt` and `hsb` are listed in
[Options and the environment](#options-and-the-environment), and those of
`nlang` in [its section](#nlang--natural-language-boolean-algebra-experimental).
The bitvector options below also work on the command line with a
`--` prefix. The following settings are accepted for compatibility.
They have no effect on the decision.

| Option | Default |
|---|---|
| `bv-blasting`, `bv-case-split`, `bv-definitional-elimination` | on |
| `bv-blastdepth`, `bv-case-split-max-tests` | 0 |
| `bv-case-split-max-growth`, `bv-defelim-max-clauses` | 16 |
| `bv-defelim-max-atoms` | 18 (0 means 30, values above 30 are refused) |
| `bv-defelim-max-subset` | 4 |
| `bv-defelim-max-rounds` | 256 |
| `bv-blasting-max-nodes` | 500000 |
| `bv-max-width` | 65535 (`set bv-max-width 0` restores this value) |

The next settings control the solver and arithmetic.

* `bv-quantifier-free-decision` lets Tau decide a closed formula whose
  binders are all of one kind by testing its quantifier-free body. It is on by default.
* `bv-bitblast-max-width` limits the width of values in the first
  attempt to decide a question on its bits. The default is 16. Zero
  skips this attempt. With a positive limit a formula containing `fex`
  or `fall` can be tried at any width.
* `bv-bitblast-max-nodes` sets the initial budget of decision diagram
  nodes in use at once (1048576 by default). Zero skips this attempt.
  A question with alternating quantifiers or `fex` or `fall` can get
  a larger table before the solver takes it.
* `bv-bitblast-qf-max-nodes` sets a separate node budget for a closed
  formula's quantifier-free body, and for `solve --min` and `--max` without
  alternating quantifiers (16384 by default). Zero leaves both to the
  solver. If the solver returns unknown on a quantified question without
  reaching a limit, Tau can retry on the bits at any width, even beyond the
  initial node budget.
* `bv-solve-timeout`: the most seconds a bitvector question may take, on its
bits and in the solver. Past it the command that asks it gives no answer and
reports the limit: `bitvector time limit reached (bv-solve-timeout, N s)`.
0 by default = no limit.
* `bv-widening`: the
[exact, widened bitvector arithmetic mode](#exact-widened-arithmetic-mode).
Off by default.

In a session built without bv, `set bv-blasting off` is an error
(`Unknown option`) and changes nothing.

## **Functions, predicates and input/output stream variables**

As in other programming languages, you can define functions, predicates (both possibly using recurrence
relations), types, but also input and output stream variables. The syntax of the commands
is the following:

* `definitions|defs`: shows the definitions of functions and predicates, the
types and the input/output stream variables of the current session, each list
numbered from 1 (the types as the `type` statement numbers them).

* `definitions|defs <number>`: shows the definition of the given function or predicate.

* `predicate_def`: defines a predicate, supporting the usage of
recurrence relations. See the Tau Language section
[Functions and predicates](#functions-and-predicates) for more information.

* `function_def`: defines a function, supporting the usage of
recurrence relations. See the Tau Language section
[Functions and predicates](#functions-and-predicates) for more information.

* `type_def`: defines an abstract data type (an alias or a tuple type). See
the Tau Language section [Abstract data types](#abstract-data-types) for more
information.

* `<name> [: <type>] := in console | in file("<filename>")`: defines an input stream
variable. The input variable can read values from the console or from a provided
file. A value is written bare (`3`, `#x01`) or as a specification writes a
constant (`{ 3 }:qlt`, `{ #x01 }:bv`); the type after the braces must be the
stream's type or its family.

* `<name> [: <type>] := out console | out file("<filename>")`: defines an output
stream variable. The output variable can write values to the console or into a
file.

In both cases `<name>` is any stream name and `<type>` is a type of the pack
(`tau`, `sbf`, `bv[n]`, `int[n]`, `float[e,p]`, `qint`, `qlt`, `hsb`, `str`, `nlang`),
a [function type](#streams-of-functions) or an abstract data type
(see [Streams](#streams) and [Type system](#type-system)). If the type is omitted
the stream is left untyped and its type is inferred on use. For example:

```
i1 : tau := in console
o1 : tau := out console
sensor : bv[8] := in file("samples.in")
```

A type or direction inferred for an undeclared stream lasts for the command
line. The next line infers it again. The session keeps stream declarations,
ADT types and active definitions, including their stream types and the
[types their calls give them](#the-type-of-a-definition). A stored formula (`%1`)
keeps the types written in it. After `sat G o[t]:bv[1] = 0`,
`sat G (o[t] != 0 && o[t] != 1)` reads `o` with the default type, as in a
fresh session; after `o : bv[1] := out console` it reads `o` as `bv[1]`. A
declaration without a type (`o := out console`) gives the stream none, and a
stream that an earlier declaration typed keeps that type. A
stream read without a type by a later line is of the default type then, and Tau
says so once when an earlier line had it with another one: `o1 is read as tau
here; in an earlier command it was sbf`.

## **Memory related commands**

The results that are formulas or terms are stored in the REPL memory, the `T`
or `F` of `sat`, `unsat`, `valid`, `realizable` and `unrealizable` included,
and so is the expression `whatis` types. The results of `solve`, `lgrs`, `run`,
`ltl`, `explain`, `subformulas` and `unrealizable_core` are only printed.
A repeated result keeps the last entry's position if the reference still
reads the same formula. Renaming a bound variable alone keeps that position.
Two entries can print alike and have different
originals, for example after a forward shift. `select` always gets a new
position. You can also store well-formed Tau
formulas or Boolean functions for later reference. To do so, you can use the following
syntax:

* `tau|term`: store a tau formula or a Boolean function in the REPL memory.
A line that starts with a command word whose argument does not fit is read
as such a term and stored, with a warning: `help nonexistent` stores
`helpnonexistent`. A line that starts with a word close to a command, or with
one that other programs use for it, is stored too, and the warning names the
command: "`satt` is no command; did you mean `sat`?".

When you copy a result, keep the signs, parentheses and types Tau prints.
They distinguish the following readings.

* In `1 <= o1[0]:sbf S&i1[0]:sbf <= 1`, `S` is a factor. A space in
  place of `&` would make it *since*. The same rule covers words
  such as `until` spelled by several factors and calls that can be formulas.
* In `x <= (fall b1 Sy) <= z` with `charvar` off, the parentheses keep
  `Sy` together.
* In `f(x)fallback&g(z)` the letters of `fallback` are factors. In
  `n&o1[0]:sbf = 0` the `n` is a factor too.
* In `(p() fallback first) U z = 0`, the call ends before `U`. This also applies to `last`.
* In `g((fex b2, b1 b2 b1))`, the two binders belong to one argument.
* A quantifier inside a call or a fallback starts a new list, as `fex` does in
  `f(fex b1 b1)`.
* A term printed as the main expression of a specification keeps its type
  just as it does on its own. For example, `1:sbf` is not the default `1` of
  type `tau`.

The same rule applies beside temporal operators. `F` can stand alone for
false, and `U`, `R`, `W` and `S` can be factors. For example, without the
`&` in `F U&x = y`, Tau reads `F U (x = y)`. These examples show what
the signs and parentheses keep together.

| Result | What to keep together |
| --- | --- |
| `F U&x = y` | The product of `U` and `x` under `F` |
| `F (U0) = y` | The variable `U0` under `F` |
| `F (Up(x))` | The predicate `Up` under `F` |
| `F (Uf(x)) = y` | The function `Uf` in the comparison under `F` |
| `x = z R U&x = y` | The product on the right of release |
| `x = z R (U0) = y` | The variable on the right of release |
| `x = G&U R y = z` | The last factor `U` on the left of release |
| `x = G&U0 R y = z` | The last factor `U0` on the left of release |
| `x = (fall b1 Sf(b1))` | The call of `Sf` inside the quantified term |
| `x = fall b1 U&b1 U y = z` | The first `U` belongs to the quantified term, the second means *until* |
| `x <= (fall b1 until(b1)) <= y` | The call named `until` inside the interval |
| `F (p(x) fallback x = y && y = z)` | Both comparisons belong to the fallback under `F` |

If you want to consult the REPL memory contents, you can use the following commands:

* `history|hist`: show all the previously stored Tau expressions.

* `history|hist <repl_memory>`: show the Tau expression at the specified REPL
memory position. A position that does not exist is an error.

In general, to retrieve a Tau expression from the REPL memory, you can use the following
syntax for `<repl_memory>`:

* `%`: to retrieve the Tau expression stored at the latest position (`%-` is
the same)
* `%<number>`: to retrieve the Tau expression stored at position `<number>`
* `%-<number>`: to retrieve the Tau expression stored at the latest position minus `<number>`

For example, `n always o1[t+1]:bv[1] = 0` leaves step 0 free. Its
result says so with `[t < 1]`. With that result at `%1`,
`sat (%1 && o1[0]:bv[1] = 1)` gives `T`. After `q() := %1`,
`sat (q() && o1[1]:bv[1] = 1)` gives `F`.

A stored formula used inside another formula keeps its free variables free: a
quantifier written around it does not bind them, wherever the position stands.
With `x:sbf = 1` at `%1`, the `x` of `ex x:sbf (x = 0 && %1)` and of
`ex x:sbf (%1 && x = 0)` is not the `x` of `%1`, so `n` gives `x:sbf = 1` for
both. To quantify a variable of a stored formula, write the formula out or
replace the variable first.

## **Expression manipulation**

You can substitute expressions into other expressions or instantiate variables
in expressions. The syntax of the commands is the following:

* `substitute|subst|s <repl_memory|tau|term> [<repl_memory|tau|term>/<repl_memory|tau|term>, ...]`: substitutes a
memory, well-formed formula or Boolean function by another one in the given
expression (this one being a memory position, well-formed formula or Boolean
function). Several comma separated `match/replace` pairs may be given in one
command; all pairs are applied simultaneously in a single pass over the input,
so every match is found against the original expression and no pair's
replacement is ever re-matched by another pair (`s x & y [x / y, y / x]` swaps
`x` and `y`). Repeating the same match pattern in two pairs is an error.
Matching uses the value of an expression: a pattern `0 - x` also matches `-x`,
including inside `abs`.
Unreplaced calls keep their names when the result is read again.
The result must remain well-typed: a replacement whose type conflicts with the
matched context (e.g. `s x:sbf & y:sbf = 0 [x:sbf / z:bv[16]]`, or mismatched
bitvector widths) is rejected at substitution time instead of storing an
ill-typed expression. Untyped expressions carry the default type (`tau`) and
an unannotated replacement adopts the matched context's type
(`s x:sbf & y:sbf = 0 [x:sbf / z]` yields `z:sbf y = 0`).
A pair whose match pattern does not occur in the input is reported with a
warning instead of silently leaving the input unchanged. An input that cannot
be type-inferred at all (e.g. bitvector arithmetic without width annotations)
is matched as parsed. The REPL prints the inference errors as warnings and
substitutes anyway: `s a + b = c [a / d]` gives `d+b = c`. Its result is still typed as a
whole, as far as the annotations in it determine the types, before anything
in it is simplified: a conflict is rejected, and so is `&`, `|`, `'` or `^` on
terms that the result makes `qlt` points
(`s (a + b = c || x & x = z) [z / w:qlt]`). A result that can then be typed in
full is simplified and stored like any other; one that cannot is stored as
built, without simplification.
Several bracket groups may follow the input: each group is applied to the
result of the previous one, while the pairs inside a group stay simultaneous.
So `s a | c [a / b] [b / d]` chains — the `b` introduced by the first group
is rewritten to `d` by the second — whereas `s a | c [a / b, b / d]` yields
`b|c`. The same match pattern may appear in different groups (that is what
chaining is for); repeating it inside one group is still an error.

* `instantiate|inst|i <repl_memory|tau|term> [<var>/<repl_memory|term>]`: instantiates a variable
by a Boolean function, or by a memory position that holds one, in the given
expression.

`instantiate` accepts the same multiple forms as `substitute`: several comma
separated `var/value` pairs in one bracket are applied simultaneously
(`i x & y [x / y, y / x]` swaps `x` and `y`), and several bracket groups
compose sequentially. The match side of every pair must be a variable, and
the same type safety and no-match reporting apply.

## **Logical procedures**

The Tau REPL also provides a set of logical procedures that allow you to check
several aspects of the given specification/well-formed formulas/Boolean functions.
The syntax of the commands is the following:

* `valid <repl_memory|tau>`: checks if the given specification is valid, that
is, whether no trace violates it, with every input stream read as an output
(see [Satisfiability](#satisfiability)).

* `sat <repl_memory|tau>`: checks if the given specification is satisfiable, that is,
whether some program meets it whatever the inputs are. It does not ask whether some
history of inputs and outputs meets it: `sat always i1[t] = 0` is `F`, although an input
can stay 0, since no program can see to it. Ask `valid !(...)` for that: `F` says that
some history meets the formula in the parentheses (see [Satisfiability](#satisfiability)).

* `unsat <repl_memory|tau>`: checks if the given specification is unsatisfiable: no
program meets it for all inputs.

`sat`, `unsat` and `valid` print `T` or `F`, or an error that names why there
is no verdict: a refusal with its reason, the user's error, an internal or
configuration error, or a limit (`time-limit`, `memory-limit`,
`bv-solve-timeout`); the full list is in [Satisfiability](#satisfiability).
The cases that are not decided are named there too.

* `solve [<options>] <repl_memory|tau>`: solves the given system of equations given
by the well-formed formula, computing a single satisfying assignment for its free
variables and its free functions, the applied names that have no definition (see
[`solve`](#solve) under function quantifiers). The available options are:
	* `--min|--minimum`: computes a minimum solution of the system,
	* `--max|--maximum`: computes a maximum solution of the system. A bitvector
	  variable gets its numerically least or greatest value, and several
	  variables of a single bitvector type are settled in order of first
	  appearance in the formula as written, bit by bit. An uninterpreted
	  constant of that type follows the same rule as an ordinary variable.
	  Variables of different types use the product order (see the `qlt` section). When the formula has
	  solutions but no extreme one is found, as in
	  `solve --min (x:sbf != 0 && x <= {a}:sbf)`, where every solution has a
	  smaller one, tau says so instead of answering `no solution`,
	* `--<type>`: uses the given type (`sbf`, `tau`, `bv[8]`, ...) for
	whatever the formula leaves untyped, as in `solve --bv[8] (x > {3})`. A formula that names another type is refused, and so
	is a quantified variable without its own annotation, which is `tau`.

  The formula behind an option needs no parentheses: `solve --min x = y`.

  Every value in the assignment is a constant: `solve x:bv[2] = y:bv[2]`
  answers `x := { 3 }:bv[2]` and `y := { 3 }:bv[2]`, where `lgrs` gives the
  reproductive solution `x := x|y`, `y := x|y`. An
  ordering system over `qlt` is solved as a whole, so related variables get
  distinct values (`solve x:qlt < y:qlt` gives `x` a smaller value than `y`),
  and its model is checked against every atom before it is printed. A `qlt`
  variable always gets one point (see the `qlt` section).

  Only the unknowns of the outer equation count, in their order before
  simplification. In
  `solve --min ({ <:s>:qlt = 1 }:tau != 0 || (x:qlt = 1 && <:s>:qlt = 0))`
  the first alternative holds because the inner `<:s>` can be 1. This leaves
  `x` free to take any rational, so there is no least solution. A call
  counts where its definition is written out. After
  `p() := <:s>:bv[1] != <:r>:bv[1]`, `solve --min (p())` minimizes `<:s>`
  first, giving it 0 and `<:r>` 1. A string named only inside a value
  places no restriction on `--min` or `--max`. An extreme solution gives every coordinate, even
  one left free by the chosen alternative. For example,
  `solve --max (x:sbf = 1 || y:sbf = 1)` gives both variables the value 1.

  When `solve` splits a set of programs by testing an output, the test
  uses values of the output type. A test on a string output can read
  `o1[0]:str = { "" }:str`. The printed solution can be used as a value
  in another command.

* `lgrs <repl_memory|tau>`: computes Löwenheim's general reproductive
solution (LGRS) of the given equation. An equation, or any formula, that
simplifies to `T` (`lgrs x:sbf = x:sbf`) gets the identity on its free
variables, `x := x`, and one that simplifies to `F`
(`lgrs (z:sbf ^ z:sbf) = 1:sbf`) gets `no solution`, as any other
unsatisfiable equation does. Through a definition the argument is simplified
before `lgrs` sees its variables, and `T` gives an empty solution block: every
value is a solution. Any other formula is refused, since `lgrs` takes one
equation between Boolean terms (not `x:sbf = 0 && y:sbf = 0`, nor a
disequation), and so is an equation of a type that is not a Boolean algebra,
such as `qlt`. A value of type `tau` in the equation is a fixed coefficient.
For example, `lgrs x:tau = { G o1[t]:sbf = <:c>:sbf }:tau` gives that
value for `x`, with the symbol `<:c>` in it. Even in
`lgrs <:c>:tau = { G o1[t] = 0 && <:c>:tau = 0 }:tau` the two occurrences
of `<:c>` are at different depths, so the solution assigns the whole block
to the outer `<:c>`. Use `solve` to ask for a particular solution.

* `normalize|n <repl_memory|rr|ref|tau|term>`: normalizes the given expression. See
the [TABA book](#the-theory-behind-the-tau-language) for details.

* `qelim <repl_memory|tau>`: eliminates the non-temporal quantifiers in the given
expression.

* `realizable <repl_memory|tau|rr>`: checks whether one strategy of the
system meets it for every input sequence and prints `T` or `F`, or an error that names
why there is no verdict: a refusal with its reason, the user's error, an
internal or configuration error (for example a missing `ltlsynt`), or a
limit (`time-limit`, `memory-limit`, `bv-solve-timeout`), or one of the cases
that are not decided (see [Satisfiability](#satisfiability)). A
specification with semantic operators (see
[Program-level combination of
specifications](#program-level-combination-of-specifications)) is `T` when
some program is in its set. To ask that question of a value, write
`realizable {G o1[t]:sbf = 0}:tau != 0`.

* `realizable <tau> after <values>`: checks whether the formula has a program that
starts later, after the steps whose values are given. The values are equations of a
stream at a fixed step with a constant, joined by `&&`; the last step they name is the
last one played, and the formula starts at the next. It is read as an update that
takes effect there (see [Pointwise revision](#pointwise-revision)): `o1[t-1]` reads
the last value played at its first step, and `[t = 0]` is that first step. An output
follows from what was played, so the same formula can have a program after one play
and none after another:

```
tau> realizable G (o1[t]:bv[4] = o1[t-1]:bv[4] + {1}:bv[4]) && G ([t < 3] -> o1[t]:bv[4] != {5}:bv[4]) after o1[0]:bv[4] = {2}:bv[4]
%1: F
tau> realizable G (o1[t]:bv[4] = o1[t-1]:bv[4] + {1}:bv[4]) && G ([t < 3] -> o1[t]:bv[4] != {5}:bv[4]) after o1[0]:bv[4] = {5}:bv[4]
%2: T
```

A formula that can depend on an earlier value that is not given is an error that says
so. A past operator begins at the first step of the formula, as in an update, and does not read
the given steps. An input that is not given can have had any value: the answer is T where one
program fits all of them, F where no value of it leaves a program, and the same error otherwise. Both formulas are written out: `%N` does not stand for one of them, and a
formula that ends in a call, as `p(o1[t])`, needs the values in parentheses, as in
`realizable G p(o1[t]) after (o1[0] = 1)`, since the letters of `after` would be read as variables
beside it. The library
has the same question as `realizable_after`.

* `unrealizable <tau> after <values>`: the complement of it.

* `unrealizable <repl_memory|tau|rr>`: the complement of `realizable`; an
error of `realizable`, an UNKNOWN among them, is its error too.

## **Normal forms**

Also, the Tau REPL includes several transformation procedures to standard forms.
The syntax of the commands is as follows:

* `dnf <repl_memory|tau|term>`: computes the disjunctive normal form of the given
expression.

* `cnf <repl_memory|tau|term>`: computes the conjunctive normal form of the given
expression.

* `nnf <repl_memory|tau|term>`: computes the negation normal form of the given expression.

* `mnf <repl_memory|tau|term>`: computes the minterm normal form of the given expression.

* `onf <var> <repl_memory|tau>`: computes the order normal form of the given
expression with respect to the given variable `x`: an equation `f = 0` that
mentions `x` becomes the two bounds `f[x:=0] <= x` and `x <= f[x:=1]'`, and
`f != 0` the disjunction of their negations. Here `<=` is the inclusion of the
Boolean algebra, and a bound `a <= b` is printed as the equation `a & b' = 0`.
A type whose `<=` is an order of its own gets the same equation and never that
order: in `bv`, where `<=` compares numbers, `onf x x & {1}:bv[2] = 0` prints
`x{ 1 }:bv[2] = 0`, which holds for 0 and 2, and not `x <= { 2 }:bv[2]`, which
holds for 1 as well. A clause that holds an arithmetic term is left as it is.

* `pnf <repl_memory|tau>`: computes the prenex normal form of the given formula:
its quantifiers are moved to its front, each given a name of its own so that
none captures another's variable, over a quantifier-free matrix. Tau reads a
formula with `always`, `sometimes` or another temporal operator by its temporal
layer, so a quantifier cannot be moved over such an operator, nor out of one,
without changing the meaning: `pnf` refuses a formula with both a quantifier
and a temporal operator with an error that says so.

## **Subformula selection**

Every command above takes a whole expression. To work on one part of it,
number its subformulas and pick one:

* `subformulas <repl_memory|tau|term>`: lists the distinct subformulas of the
given expression, one per line as `<n>: <subformula>`, numbered from 1 in the
order they appear: the expression itself is 1, each formula comes as it
appears and the terms under a formula come after it. A subformula that occurs
twice is listed once, where it first appears. The list changes nothing in the
memory.

* `select <n> <repl_memory|tau|term>`: stores the `n`-th subformula of the
given expression, with the numbering of `subformulas`, at a new memory
position and prints it. Where several occurrences have the same value,
the first supplies the spelling for later use. An `n` past the last
subformula is an error naming how many there are.

A selection is an expression like any other, so every command works on it,
and `substitute` puts a result back. With `x = 0 && ex y (y = 0 && x = 1)` at
`%1` (printed with its bound variable named `b1`), `select 5 %1` stores the
quantified part at `%2`, `qelim %` stores
`x = 1` at `%3`, and `s %1 [%2 / %]` replaces the quantified part of the
original by it: `x = 0 && x = 1`.

## **Specification execution**

Finally, you can run a given Tau specification. The syntax for the commands is:

* `run|r <repl_memory|tau>`: runs the given Tau specification; one with
semantic operators runs as its compiled specification, whose hidden streams are
solved every step and never printed. Give the specification without
braces. At a prompt for an input value, `q` or `quit`
ends the run, unless the stream's type reads the word as a value: an `sbf`
stream reads `q` as the variable `q`, and there `quit.` ends the run.

  A step asks for the inputs that the specification still reads there beside
  the values already played, in the order of their names, compared character
  by character: `abe` before `zed` and `i10` before `i9`, whatever the order of
  their declarations. When the values of a run come through a pipe, one line
  each, the lines must stand in that order. An input that is read only under
  `[t > 0]` has no line for step 0, and one that is read in
  `o1[t] = i1[t] || ([t > 0] && o2[t-1] = 1)` has none for the step after an
  `o2 = 1`. An input with a file of its own (`in file("<filename>")`) does not
  depend on the order. The first line of the file belongs to step 0, and every
  step after it has a line of its own, also one that does not read the stream:
  its line is skipped.

* `run N steps <repl_memory|tau>` (or `run N step`): runs the specification for exactly `N` steps
and keeps the session; `run N steps` continues the stored session for `N` more
steps and a bare `run` continues it until it ends or needs input. A formula that
is refused starts no run: the stored session stays, and a warning says so. A step that
fails, for instance on an output file that cannot be written, ends the run and
prints the error.

* `stop`: discards the stored run session.

* `memory`: prints the stored run session's current variable-to-value map.

* `unrealizable_core <repl_memory|tau>` prints a subset-minimal conflicting set of top-level
  conjuncts (`always (A && B)` counts as `always A` and `always B`, and
  `c -> A && B` as `c -> A` and `c -> B`). This is the REPL form
  of `api::unsat_core`. It prints `realizable` for a realizable specification.
  Every statement starts at step 0, as for `realizable` (see
  [Lookback initialization](#lookback-initialization)): `always o1[t] = 1`
  conflicts with `o1[0] = 0` at step 0. A specification that a missing sample can change
  is refused, naming the read, and gets no core.
  The conjuncts are those the start at step 0 writes: `always B` over a
  lookback k counts as its instances at the steps before k and
  `always ([t > k-1] -> B)`, and one that reads ahead is printed with the step it
  starts at, `always ([t < k] || B)`. Each says its start itself: dropping a conjunct
  does not start the others earlier. For an instance that reads a missing sample the core
  prints what it asks whatever that sample is, so the core conflicts in every case. If it
  needs a comparison both ways, as the condition of `? :`, an output `o_choice_0[0]` stands
  for the truth of that comparison, and a warning says which one it is.

* `explain <repl_memory|tau>`: says why a specification is unrealizable. It
  prints the unrealizable core, then the environment's counter-strategy
  against the core: an automaton over props it names with their atoms
  (`p0 := i1[t]:bv[1] = 0`), which picks the inputs of a step from the outputs
  before that step. A core with no model loses for the system whatever the
  inputs: its counter-strategy is `any inputs`. When there is none to print,
  `no counter-strategy:` says why: the environment's strategy is no finite
  automaton, or the core went to the [LTL pipeline](#realizability-algorithm),
  whose data game and safety fixpoints build none, and ltlsynt gave none. A
  time limit met there ends the command with that limit's error.

* `ltl <repl_memory|tau>`: prints how a formula with temporal operators is
  decided, and the verdict `realizable` gives. Where the
  [direct fixpoint route](#direct-fixpoint-route) decides it, that is the
  comparisons the formula reads (`p0`, `p1`, ...), the game (its positions, who
  moves at each and with which priority, and the condition of each move) and
  the finite machine of the strategy that wins it, or that the environment
  wins. The parts of a conjunction that share no output have a game each. For
  what goes to the [LTL pipeline](#realizability-algorithm) it prints the data
  atoms, the propositional skeleton (with the temporal testers of `S` and
  `T`), and, when `ltlsynt` gives a strategy, its automaton and, for each
  of its edges, whether the data can make that step at every input that
  leads to it. The last lines before the verdict say
  how `run` executes the formula, using the strategy of the data game
  or the machine that `ltlsynt` gave, written as
  the safety formula of its steps.

# **Web IDE**

A full-featured browser-based IDE for composing, navigating, debugging, and
running Tau programs.  It is a Python local webserver that wraps the `tau`
binary and exposes every REPL command through a modern editor UI.

## Running the IDE

### Quick start (one command)

The launcher script builds the tau binary (if it finds none), creates a Python
virtual environment, installs dependencies, and starts the IDE. On Windows it
cannot build tau: build it first with `./dev preset release-msvc-tau` (see
[What the launcher does](#what-the-launcher-does)), or start without it with
`-SkipBuild`.

```bash
# Linux / macOS
./run-ide.sh
```

```powershell
# Windows (PowerShell)
.\run-ide.ps1
```

Then open **http://localhost:8080** in your browser.

**Options:**

| Flag | Effect |
|------|--------|
| `--host 0.0.0.0` | Listen beyond this machine (default `127.0.0.1`; PowerShell: `-BindHost`). See [Network access](#network-access) |
| `--port 9090` | Use a different port (PowerShell: `-Port 9090`) |
| `--jobs 4` | Parallel build jobs (default: half your cores); `run-ide.sh` only |
| `--skip-build` | Skip C++ build (IDE still works for editing, help, grammar, visualization, AI; PowerShell: `-SkipBuild`) |
| `--help` | Show all options (PowerShell: `Get-Help .\run-ide.ps1`) |

> The IDE works for editing, syntax highlighting, help, grammar browsing,
> visualization, and AI assistance **without** the tau binary.  Run, Eval,
> the quick actions and the REPL panel need the binary. They work as soon as
> the server finds one, without a restart.

### What the launcher does

1. **Locates Python 3.10+** — tries `python3`, then `python`
2. **Builds the tau binary** unless `--skip-build` is given or it finds one
   (in `build-Release`, `build/release`, `build-RelWithDebInfo`,
   `build/relwithdebinfo`, `build-Debug`, `build/devel`, `build/debug`, then
   on `PATH`):
   - On a system with `apt-get`, runs `scripts/setup-ubuntu-ci-deps.sh`,
     which installs packages with `sudo`, adds the ubuntu-toolchain-r PPA
     when gcc-13 is missing and, on amd64, the Spot repository and its
     `spot` package
   - Initializes git submodules
   - Downloads the `ankerl/unordered_dense` v4.4.0 header into
     `external/parser/external/ankerl/` when it is missing; the parser SDK
     installs it in place of the header of the dependency store
   - Adds `#include <mutex>` to `external/parser/src/utility/tree.tmpl.h`
     when that file lacks it
   - Runs `./dev preset release-tau -DTAU_BUILD_JOBS=<jobs>` → produces
     `build/release/tau`

   `run-ide.ps1` installs no packages and configures `cmake ..` in
   `build-Release/` with the default generator and compiler, which on
   Windows is cl.exe, and tau does not build with cl.exe. On Windows, build
   tau first with `./dev preset release-msvc-tau` (→
   `build/release-msvc/tau.exe`), which `run-ide.ps1` finds.
3. **Creates a Python venv** at `.venv/` (skipped if it already exists)
4. **Installs Python deps** from `ide/requirements.txt`
5. **Starts the IDE server** with the host, the port and the binary it found
   (`--tau-binary`)

### Build variants

If you prefer to build manually:

| Command | Binary location | Use case |
|---------|----------------|----------|
| `./dev preset release-tau` | `build/release/tau` | Normal use (fastest) |
| `./dev preset debug-tau` | `build/debug/tau` | Debugging with symbols |
| `./dev preset relwithdebinfo-tau` | `build/relwithdebinfo/tau` | Profiling |
| `./dev preset release-msvc-tau` | `build/release-msvc/tau.exe` | Windows (clang-cl) |

The IDE server takes the first binary it finds in `build-Release`,
`build/release`, `build-RelWithDebInfo`, `build/relwithdebinfo`,
`build-Debug`, `build/devel` and `build/debug`, or in the MSVC folders of
the release, devel and debug builds (`build/release-msvc`,
`build/release-msvc-arm64`, ...), and then the `tau` on `PATH`; a legacy
`build-Release/tau` comes first. `--tau-binary` names the binary instead.

### Manual setup (if you prefer not to use the launcher)

```bash
cd tau-lang
python3 -m venv .venv
source .venv/bin/activate      # ⬅ MUST activate before pip install
pip install -r ide/requirements.txt
python -m ide.server --port 8080
```

The server runs at most `TAU_IDE_MAX_CHILDREN` tau processes at once for the
one-shot commands (1 by default), and a request waits for a slot. Eval, Run,
normalize, the checks and substitute stop after 30 s, `whatis` after 10 s
and solve after 60 s; the REPL panel has no such bound.

### Network access

The IDE has no authentication, and a spec can overwrite any file the user can
write through `out file(...)`.  The server listens on `127.0.0.1` unless
`--host` says otherwise, and it refuses with 403 any request whose `Origin` is
not its own or whose `Host` is not an allowed name, so a web page open in the
same browser cannot reach it.  The allowed names are `localhost`, `127.0.0.1`,
`::1`, the `--host` value, each `--allowed-host NAME` and the comma-separated
`TAU_IDE_ALLOWED_HOSTS`.  With a wildcard such as `--host 0.0.0.0`, name the
address browsers use: `python -m ide.server --host 0.0.0.0 --allowed-host
ide.example.org`.  The launchers pass no `--allowed-host`, so with
`./run-ide.sh --host 0.0.0.0` set `TAU_IDE_ALLOWED_HOSTS`.  A refused
WebSocket (the REPL panel) is closed with code 1008 instead of a 403.

### Troubleshooting

| Problem | Fix |
|---------|-----|
| configure stops with `cannot resolve the unordered_dense package` | The dependency store fetches the pinned v4.4.0 commit from GitHub, or reads the package from `TAU_STORE_REMOTE`: allow the fetch, or set `TAU_STORE_REMOTE`. A header copied under `external/parser/external/ankerl/` does not replace the package |
| `externally-managed-environment` error | You forgot to activate the venv: run `source .venv/bin/activate` first |
| `pip install` fails with permission error | Use the launcher script or create a venv manually (see above) |
| `python3: command not found` | Try `python` instead of `python3`; ensure Python 3.10+ is installed |
| `No module named 'uvicorn'` | Make sure you activated the venv (`source .venv/bin/activate`) before running |
| Port 8080 already in use | `./run-ide.sh --port 9090` |

### Custom binary location

```bash
python -m ide.server --port 8080 --tau-binary /path/to/tau
```

## IDE Features

| Area       | What you get |
|------------|-------------|
| **Compose** | Syntax highlighting, autocomplete of commands, keywords and operators, starter templates, file tabs |
| **Navigate** | Sidebar explorer with the demo scripts of `demos/` (stepped through with `Ctrl+Enter`) and the templates, command palette (`Ctrl+Shift+P`), go to line (`Ctrl+G`) |
| **Debug**   | `whatis` type inspection, grammar tooltips on hover, the parse tree in the Visualize panel |
| **Run**     | Execute specs (`Shift+Enter`), evaluate formulas (`Ctrl+Enter`), quick actions (SAT / valid / normalize / DNF / CNF / …) |
| **Help**    | 10 searchable help topics, a grammar reference (the commands from `parser/tau.tgf`, the rest a summary, and the raw grammar), keyboard shortcut reference |
| **Visualize** | Timeline diagrams for temporal operators, AST tree view, color-coded operator legend |
| **AI** | LLM-powered (DeepSeek, OpenAI or Anthropic) NL ↔ Tau translation, context-aware code assistance, code explanations |

### Keyboard shortcuts

| Shortcut          | Action                 |
|-------------------|------------------------|
| `Ctrl+Enter`      | Evaluate selection/line |
| `Shift+Enter`     | Run specification      |
| `Ctrl+Space`      | Autocomplete           |
| `Ctrl+/`          | Toggle comment         |
| `Ctrl+Shift+P`    | Command palette        |
| `Ctrl+Shift+V`    | Visualize formula      |
| `Ctrl+N`          | New file               |
| `Ctrl+O`          | Open file              |
| `Ctrl+S`          | Save file (download)   |
| `Ctrl+G`          | Go to line             |
| `Tab` / `Shift+Tab` | Indent / unindent    |
| `F1`              | Toggle help panel      |
| `Escape`          | Close the palette or the API-key dialog |

In the REPL panel, `Up` and `Down` walk the command history, `Ctrl+L` clears
the panel and `Ctrl+C` stops the running command. The session goes on; at
the prompt, and on Windows always, that REPL ends, and the next command
starts a new one.

Run gives a
console input no value, so its run ends at the first step that reads one;
`run` in the REPL panel asks for the values.

## Grammar Integration

When the server starts, the IDE reads its REPL commands and their aliases
from the `cli_command` production of `parser/tau.tgf`, and its type names
from the descriptors of the algebras
(`src/boolean_algebras/<id>/*_descriptor.tmpl.h`). The keywords, the
operators, the summaries of the `wff`, `bf` and constraint
productions and the line on each command are written in `ide/grammar.py`.
From these come:

- **Token categories** for syntax highlighting and the **autocomplete
  entries**
- **Grammar reference panel** in the help sidebar: the commands, the
  summaries, the operators, the types and the raw text of `parser/tau.tgf`
- **Hover tooltips** — hover a highlighted token in the editor to see the
  summary whose syntax holds it, or the line of its command

Restart the server after a change of `parser/tau.tgf` or of an algebra: the
commands and the types follow. An operator or a keyword the grammar gains
needs an edit of `ide/grammar.py`.

## Temporal Formula Visualization

Click the **Viz** button or press `Ctrl+Shift+V` to visualize the selection,
or the whole editor content.  The visualization panel shows:

- **Timeline diagram** — SVG rendering showing how temporal operators behave over
  time steps.  `G` spans all steps, `F` highlights eventual satisfaction, `U`
  shows the handoff point, etc.
- **AST tree** — the parse tree the page builds of the formula, with
  color-coded nodes for each operator type
- **Operator legend** — all temporal operators with their semantics and colors

This is a presentation/teaching aid — useful for understanding what a formula
means over time.

## AI Assistant

The IDE includes an AI assistant for working with Tau code, answered by one
of three providers: `deepseek` and `openai` (chat completions) and
`anthropic` (the Messages API, through the `anthropic` Python package that
`ide/requirements.txt` installs).
Click the **AI** button in the top bar or use the AI tab in the bottom panel.

**Setup:** Pick a model in the selector; the model names its provider.  Click
the gear icon to enter the API key of that provider.  The IDE keeps one key
per provider in the browser's `localStorage`.  A key goes with a request to
the IDE server, which stores none and passes it to that provider's API and
nowhere else.

**Server-side defaults:** a request names its provider, model and key.  For
what a request leaves out, the server reads `TAU_LLM_PROVIDER` (default
`deepseek`), `TAU_LLM_MODEL` (default: `deepseek-reasoner` for `deepseek`,
`claude-opus-5-5` for `anthropic`, none for `openai`, which must be given a
model) and the provider's own `DEEPSEEK_API_KEY`, `OPENAI_API_KEY` or
`ANTHROPIC_API_KEY`.  `TAU_LLM_MODEL` is a model of the provider
`TAU_LLM_PROVIDER` names, `deepseek` when it is unset, and applies to a
request for that provider only.  `TAU_LLM_API_KEY` applies only when
`TAU_LLM_PROVIDER` is set, to a request for that provider, so a key never
reaches another provider.  The selector opens on the server's default model.  `python -m ide.server
--llm-provider anthropic --llm-model claude-opus-5-5` gives the first two on
the command line.  With a key in the server's environment the browser needs
none, and anyone who can reach the server's port can spend it: keep the
default `--host 127.0.0.1` in that case.

**Three modes:**

1. **Ask (context-aware)** — "How do I add a liveness property to this?" The
   assistant sees your entire editor content and provides code snippets that
   integrate with your existing program.

2. **Generate from NL** — Describe what you want in plain English and the
   assistant generates complete Tau code.  The generation prompt includes the
   full grammar, language semantics, worked examples, and common-mistake
   avoidance rules.

3. **Explain code** — Select code (or use the full editor content) and get a
   structured natural-language explanation: one-sentence summary, operator-by-
   operator breakdown, I/O behavior.

**Models:** Choose between DeepSeek R1 (reasoning, slower, more accurate),
DeepSeek V3 (fast chat) and Claude Opus 5.5 (Anthropic).  An OpenAI model is
reached as the server's default (`python -m ide.server --llm-provider openai
--llm-model <model>`), which the selector adds.  The prompt of every mode
also carries the first 40000 characters of this README.

Generated code can be inserted at cursor or replace the editor content with one
click.


# **Developer infrastructure**

For readers of the code: some headers and what they are for. How a
specification is decided is described under
[Realizability algorithm](#realizability-algorithm).

## Core synthesis algorithms

| Header | Status | Purpose |
|--------|--------|---------|
| `src/ltl_synth_game.h` | Serves the data game | Synthesis game parser (`parse_synth_game_hoa`): the parity game `ltlsynt --print-game-hoa` prints, with its players, labels and the priorities of its acceptance (`acceptance_holds`, `parity_priorities`); `call_ltlsynt_game` asks `ltlsynt` for it. |

## Supporting infrastructure

| Header | Purpose |
|--------|---------|
| `src/parse_error_hint.h` | `classify_parse_error(formula)` for actionable parse error messages. |
| `src/tau_lang_api.h` | The engine functions under `api<node>` (`get_nso_rr`, `is_tau_formula_sat`, `run`), and the preparation a caller that calls them directly does itself. |

# **The C++ API and language bindings**

Besides the executable and the REPL, the framework is usable as a library.

Each process decides one question at a time, so calls from different threads
must take turns, and `reset` ends every interpreter in the process.

The public C++ API is [`src/api.h`](src/api.h). All operations are exposed as
static methods on `api<node>`, and cover parsing (`get_spec`, `get_formula`,
`get_term`, `get_definition`, ...), printing, substitution and instantiation,
the logical procedures, the normal forms and the execution of specifications
(`get_interpreter`, `get_inputs_for_step`, `step`). These operations come in
three overload families, on text, on a tree (`tref`) and on a handle that
keeps its tree alive (`htref`, which the `geth_*` parsers give), and they
return a `result<T>` that carries the value or a report. `get_interpreter` applies
a definition registered with `get_definition` to a call of it, as the REPL's
`run` applies a session definition. An interpreter keeps the definitions
registered when it was built: one registered later changes neither its steps
nor a revision given to `update` or `can_extend`. The streams of an interpreter
and their types are its own. A program can hold many interpreters and use them in
any order, and two of them can give one stream different types. What an interpreter
does depends on its specification and on what it was given, not on what else the
program did: a rule that names a stream without a type takes the type its own
interpreter gives the stream, or `tau`. Building an interpreter from text, updating
it and a question on text (`sat`, `unsat`, `valid`, `realizable`, `unrealizable`,
`unsat_core`, `solve`, `can_extend`) leave no inferred stream type behind.
The session keeps the definitions and stream declarations of `get_definition`,
the [types taken by registered definitions](#the-type-of-a-definition)
and the types that reading a specification
into a tree and rewriting a formula (`get_spec`, `infer`, the normal forms, ...) give
the streams; `reset_definitions` drops them.
`last_update` tells what became of the update the last `step`, `update` or
`can_extend` was given: `none`, `applied`, `unchanged` or `refused`, the reason
of a refusal, and the revision before and after it (the tables are in
[Pointwise revision](#pointwise-revision)). `update` and `can_extend` take their
text with or without the `.` that ends a specification. `take_step` is `step`
with the inputs by stream name: it returns the outputs, each with the name of its
type, and the result of the update, or the inputs the step still needs, and then
no step was taken.
`preview` tells what an update would break: what would become of it, and each statement given so
far that would lose steps, with the condition under which it would
([Pointwise revision](#pointwise-revision)).
`query` gives the same answer as `take_step` without taking the step: the run stays
as it was, whatever was asked. `clone` gives a second run that goes on from the
step the first is at; nothing done to one changes the other. It has none of the
streams of the first, so it reads no input but the values given to its steps and
writes no file or console; `interpreter_options` gives it streams of its own.
`checkpoint_of` keeps the state a run is in, and `restore` puts the run back into it,
any number of times: the step, the specification with its revisions, and the values
it remembers. The streams of the run are not put back: what was written stays
written, while an input file gives each step its own row again (one that can be read
only once, a pipe, ends the run with an error there). A run takes a checkpoint
of itself or of a clone of itself. To apply several updates together or not at all,
apply them to a clone, and `restore` the run from a checkpoint of the clone when each
was accepted.
`unsat_core` returns a subset-minimal set of conflicting conjuncts in source
order, or an empty list if there is no conflict. See [Lookback initialization](#lookback-initialization)
for the start at step 0. `reset` returns the process to a fresh
state, freeing every tree node no `htref` holds. Global switches such as
`set_charvar`, `set_preprocessing`, `set_ba_component_factoring`,
`set_indenting`, `set_highlighting`, `set_colors`, `set_ltl_propositions` and
`set_severity` mirror the command line options, and `set_print_types` prints
the type of every variable and constant, as `--print-types` does. Each switch
and mode has a getter of the same name (`get_charvar()`, `get_preprocessing()`,
`get_print_types()`, `get_severity()`, ...). The limits of core have
setters named after their options (`set_block_max_splits`,
`set_time_limit`, ...; `ltl-refinement-rounds` has
`set_ltl_max_refinement_rounds`), and
so do `ba-decision-pins` and `bv-blastdepth` (`set_ba_decision_pins`,
`set_max_blast_reentry_depth`). Each has a getter beside it
(`get_time_limit()`, ...) that reads back the value in force, with a
cap read as 0 when unlimited. `tau_init()` declares the options of core and
of the algebras of the pack. A program
then reads the environment with `idni::options().load_env("TAU_")`. The `tau`
executable, a compiled program and the bindings do this at start. `count_limits()` lists every count limit as a
name, a setter and a getter. The ctypes binding reaches the limits through
it, and the Python module takes its getters from it. Every
option, of core and of each Boolean algebra, is in the options repository
`idni::options()` under the name it has on the command line, without the
dashes in front: `set_option("bv-widening", "on")` or
`set_option("bv-defelim-max-atoms", "5")` writes it through its own reading
and check, and empties the caches as a typed setter does; `get_option(name)`
reads it back as text; both answer an error for a name the build does not
declare, `set_option` also for a value the option refuses, which keeps the
value it had; and `option_names()` lists the names the build has (the same as
`idni::options().set_text`, `get_text` and `names()`). An empty text gives
every option its default: `ltl-alg` reads it as `auto`, `ltl-propositions`
as `hybrid`, `ltl-semantics` as `infinite`, and
an option whose default is empty returns to it. `nlang-api-key` reads `set` or
`unset`.

The underlying tree representation is documented in
[`docs/tau_tree.md`](docs/tau_tree.md), and
[`docs/adding_base_bas.md`](docs/adding_base_bas.md) describes how to add a new
base Boolean algebra. [`docs/design/`](docs/design/README.md) explains why the larger
parts of Tau are built the way they are. For development conventions, standalone
runners and testing notes see [`DEVELOPMENT.md`](DEVELOPMENT.md).

Python bindings are provided via
[nanobind](https://github.com/wjakob/nanobind) in
[`bindings/python`](bindings/python) and built with the `release-binding-python`
preset (see [Compiling the source code](#compiling-the-source-code)). They
expose the interpreter part of the API together with a set of stream
implementations (console, file, and in-memory vector streams) so that inputs and
outputs can be driven from Python. The import initializes the engine and
reads the `TAU_*` variables; `tau.init_report()` gives the report, and after
a failed initialization the decisions, the interpreter calls and the options
by name raise `RuntimeError`. `get_interpreter` and `step` return a
`tau.result`: `unwrap()` gives its value or raises with its report. An
interpreter also takes revisions (`update`, `can_extend`, `preview`) and tells its
state (`current_spec`, `spec_revision`, `time_point`), `current_state` names the place of
the strategy that the run stands at (0 at the start; of two names of one run only whether
they are the same means something). Where supported, `admissible_outputs(n)`
lists up to `n` choices without advancing, including possible values for
required inputs still unknown. With the same fixed inputs and no
`output-prefer`, the first choice is the one `step` takes. `last_update`
tells what became of the last update.
`interpreter.step(inputs)` takes one step with the inputs by stream name. Its
value has the `outputs` by name, the inputs that are `missing`, when no step was
taken, and the `update` of the step:

```python
i = tau.get_interpreter("always (u[t] = i0[t] && o1[t]:bv[8] = i1[t]:bv[8]).").unwrap()
r = i.step({"i0": "always o2[t]:bv[8] = { 7 }:bv[8].", "i1": 1}).unwrap()
int(r.outputs["o1"])        # 1
str(r.outputs["o1"])        # '{ 1 }', which reads back as the same value
r.outputs["o1"].type        # 'bv[8]'
r.update.status             # 'applied'; 'none', 'unchanged' or 'refused' otherwise
r.update.reason             # None; 'unsat', 'type', ... of a refused update
r.update.revision           # (0, 1): the revision before and after
i.step({"i0": "F."}).unwrap().missing   # ['i1']
```

`interpreter.query(inputs)` returns what `step` would, without taking the step. A
clone goes on by itself, and a checkpoint is a state to go back to:

```python
q = i.query({"i0": "F.", "i1": 200}).unwrap()   # i is as it was
j = i.clone()                                   # also copy.copy(i), copy.deepcopy(i)
cp = i.checkpoint()                             # cp.time_point, cp.spec_revision
i.step({"i0": "F.", "i1": 3})
i.restore(cp)                                   # before that step again
i.restore(j.checkpoint())                       # i goes on from where j is
```

`clone` and `checkpoint` return the object itself, or raise `RuntimeError` with the
report. A clone has no streams, unless `clone(options)` gives it some: its inputs are
given to `step`, which returns its outputs.

An `int` given to a bitvector stream is the number it is, `1` among them. `True` and
`False` are the top and the bottom of a type without numbers (and of `bv[1]`); a
number given to such a type is a `TypeError`. A `str` or `bytes` given to a stream of
the type `str` is the string itself, not Tau syntax. The decision procedures `sat`, `unsat`,
`valid`, `realizable` (alias `is_realizable`) and `unrealizable` take a full
specification and return a `tau.result` whose value is the verdict, or `None`
when the spec does not parse or gets no verdict. `realizable_after(spec, played)` asks
whether the spec is realizable after the steps whose values `played` gives, as
`"i1[0] = 1 && o1[0] = 0"`. `unsat_core(spec,
realizability=True)` returns a `tau.result` whose value lists the conjuncts
that are already unrealizable, or unsatisfiable with `realizability=False`.
See [the result of a call](docs/tau_result.md) for when the list is
subset-minimal or empty. A decision and a build leave the stream types of
the process as they were: the streams of an interpreter and their types are its
own. `reset_definitions()` drops the definitions,
the stream declarations and the stream types. `reset()` returns
the engine to a fresh state, as the REPL `reset` command does. An interpreter
built before the call is released: `interpreter.released` reads `True`, and a
call on it gives an error. See
[`docs/tau_result.md`](docs/tau_result.md) for the result type.

```python
import tau   # the built module lives in <build dir>/bindings/python/nanobind

i_stream = tau.vector_input_stream(["T", "F", "T"])
o_stream = tau.vector_output_stream()

opts = tau.interpreter_options()
opts.input_remaps["i"] = i_stream
opts.output_remaps["o"] = o_stream

interpreter = tau.get_interpreter("G(o[t] = i[t]).", opts).unwrap()
for _ in range(3):
    tau.step(interpreter)

print(o_stream.get_values())   # ['T', 'F', 'T']
```

The module also carries the api's runtime budgets and engine switches under
the same names (`tau.set_time_limit(120)`,
`tau.set_memory_limit(2000)`, `tau.set_preprocessing(False)`, ...), a
getter for each budget (`tau.get_time_limit()`,
`tau.get_memory_limit()`, `tau.get_gc_growth_factor()`, ...) and every
option by name: `tau.option_names()` lists the names, and
`tau.set_option("bv-widening", "on")`,
`tau.set_option("nlang-provider", "anthropic")` and `tau.get_option(name)`
return a `tau.result` that carries the text the option reads.
`tau.set_severity("error")`, `tau.set_charvar`, `tau.set_indenting`,
`tau.set_highlighting`, `tau.set_print_types` and `tau.set_colors` are the
output switches of the CLI. Each switch, an engine switch such as
`tau.set_preprocessing` included, has a getter of the same name
(`tau.get_charvar()`, `tau.get_preprocessing()`, `tau.get_severity()`, which
gives the word).
**The module writes nothing to the standard output and error of the process.**
What the engine has to say is in the report of the call: `report.warnings`,
and `report.infos` for the lines `tau` prints as it works, down to the level of
`set_severity`. The outputs of a step are its result; an interpreter prints them
only when it was built with the console on, or on a stream given for it in
`output_remaps`. `tau.set_message_handler(f)` gives the messages to
`f(severity, text)` in place of the reports, once the call that gave them has
ended. An input stream with no value given and no stream in `input_remaps` is not
asked for on the console: the step is not taken, and `report.awaiting_input` is
`True`. `tau.set_console(True)` gives the console back to the engine: messages
are printed, and so are the outputs of the interpreters built from then on. In C++
the console is on from the start, as `tau` uses it, and `api<node>::set_console` and
`set_message_handler` turn it off.

A call releases Python's lock while the engine works, so the other threads of the
program go on, and one of them can cancel the call (see
[Time and memory limits](#time-and-memory-limits)). The engine works on one call at a
time: calls of several threads take turns. Ctrl-C ends a call of the main thread
with `KeyboardInterrupt`, except while the bitvector solver works on one question.

The library prints plain text: `tau.set_highlighting(True)` adds ANSI colors
only after `tau.set_colors(True)`, and only when that call comes before the
first formula the process prints, which fixes the colors of highlighting.

Further examples are in [`tests/bindings/python`](tests/bindings/python).

The ctypes binding ([`bindings/python/ctypes`](bindings/python/ctypes), built
with `-DTAU_BUILD_BINDING_PYTHON_CTYPE=ON`) reaches the same budgets by name
through its C ABI (`tau_lang_set_limit`, `tau_lang_get_limit`,
`tau_lang_limit_names`, and the `tau_lang_set_*` / `tau_lang_get_*` pairs of
the gc growth factor and the synthesis algorithm). Its
`tau_lang.py` spells them like the nanobind module
(`tau_lang.set_time_limit(60)`,
`tau_lang.get_limit("time_limit")`). Every option, the ones the
algebras declare included, is reached by its command-line name through
`tau_lang_set_option`, `tau_lang_get_option` and `tau_lang_option_names`
(`tau_lang.set_option("bv-bitblast-qf-max-nodes", "0")`, which returns the
text the option reads afterwards, `tau_lang.get_option("ltl-semantics")`,
`tau_lang.option_names()`); an unknown name or a bad text raises and leaves
the option as it was. The binding reads the `TAU_*` variables at its first
call, and a bad value there answers every call with an error. Any thread may
call it, and the engine runs one call at a time. `tau_lang.decide(spec)`
decides realizability, and `tau_lang.synthesize(spec)` gives a machine that
`tau_lang.mealy_step` plays. `tau_lang.mealy_step`
returns `{"outputs": {"o1": "..."}, "state": 1}`, `state` being the step count,
and `tau_lang.reset()` releases every machine. The JavaScript
`interpreter_step` answers in the same shape, and `reset` there does the same.

The JavaScript module of the WebAssembly build ([`bindings/js`](bindings/js))
carries the same budgets and switches under the same snake_case names
(`tau.set_time_limit(60)`, `tau.set_memory_limit(n)`,
`tau.set_preprocessing(false)`,
`tau.set_bf_dependence_max_nodes(n)`, `tau.tref_count()`, ...), reads each budget
back with the getter of the same name (`tau.get_memory_limit()`,
`tau.get_time_limit()`, `tau.get_gc_growth_factor()`, ...), and
carries every option by name (`tau.option_names()`,
`tau.set_option("ltl-strategy-max-states", "5")`, `tau.set_option("qlt-cells-budget", "0")`,
`tau.get_option(name)`, which return the text the option reads, or `null`
with the reason in `tau.get_last_error()` for an unknown name or a bad text).
Its other functions are `get_spec`, `normalize_formula`, `sat`, `unsat`,
`valid`, `solve`, `to_str`, `reset_definitions`, `reset` and the
`interpreter_*` step API (see [`bindings/js/README.md`](bindings/js/README.md));
it has no `realizable`, `unrealizable` or `unsat_core`.
The WebAssembly build cannot run `ltlsynt`, so the options of that route and
of the data game played on its game (`set_ltl_algorithm`, `set_ltl_propositions`,
`set_ltl_self_check_steps`, `set_ltl_strategy_max_states`,
`set_ltl_fixed_step_split_max_bits`, `set_ltl_max_game_aps`, `set_ltl_compositional`, `set_ltl_minimize_strategy`,
`set_ltl_verify_strategy`,
`set_ltl_window_max_paths`, `set_program_set_max_disjuncts`,
`set_ltl_max_observations`,
`set_ltl_mealy_max_states`, `set_ltl_mealy_max_edges`,
`set_compile_max_table_edges` and `set_compile_build_timeout`) have no
counterpart there, and neither has `set_max_blast_reentry_depth`, whose `bv`
algebra the WebAssembly build leaves out. A command whose answer needs
`ltlsynt` ends there with a configuration error that says so. So do a `solve` and a `run` whose clause
looks back when only its game decides it, such as
`solve x:tau != 0 && x < {G o1[t-1] = 1}:tau`. `normalize` leaves a constant
of type `tau` whose zero test needs the game undecided, with the same message.

On Linux arm64 the binding builds and tests both natively and by cross
compilation with `./dev preset release-arm64-all`, which runs its tests under
`qemu-aarch64`. The `tau_wheel` target packs the same module into a wheel for
every package platform: Linux x86_64 and arm64, macOS arm64 and x86_64, and
Windows x86_64 and arm64 (MSVC), one for each of CPython 3.14 and 3.15.

# **The Theory behind the Tau Language**

* GS Paper [Guarded Successor: A Novel Temporal Logic by Ohad Asor](https://arxiv.org/abs/2407.06214)
* TABA book [Theories and Applications of Boolean Algebras by Ohad Asor](./docs/Theories-and-Applications-of-Boolean-Algebras-0.25.pdf) (In works).
* YouTube lecture series on [Atomless Boolean Algebra by Ohad Asor](https://www.youtube.com/watch?v=lNU1wS5rqtg&list=PLav2klOnTUlOeakJCbLZxoib_x0jYAQ5f&index=2).


# **Known issues**

* See [Known LTL limitations](#known-ltl-limitations) for temporal formulas that can remain undecided. These and the following are gaps in Tau.

* Simplification and performance:
  * Equalities between variables are propagated only through plain
    conjunctions and disjunctions, not under quantifiers, temporal operators,
    `->`, `<-`, `<->`, `^^` or `?:`, so such formulas can grow before they simplify.
* The fixpoint enumeration
  of recurrence relations has no cap on its steps: a recurrence whose
  steps keep changing without reaching a fixpoint or a loop runs until the
  `time-limit` or the `memory-limit` of the command is reached, or is refused as
  undecided when comparing its steps over the traces takes too much work (see
  [Functions and predicates](#functions-and-predicates)).
* A fixpoint call over two indexes reads an earlier row as a whole or at a written number,
  and not at the index that runs inside (see [Several indexes](#several-indexes)).
* `pnf` gives no prenex normal form for a formula with both a quantifier and
  `always`, `sometimes` or another temporal operator: it refuses it with an
  `unsupported_operation` error. There is no algebraic normal form (`anf`).
* LTL-specific:
  * Write the time index on every stream: `G(o1[t]:sbf = i1[t]:sbf)`. Without
    it `o1` and `i1` are ordinary variables, not streams: `G(o1:sbf = i1:sbf)`
    parses, but `realizable`, `run` and the other specification commands
    refuse it ("i1, o1 are free variables").
* The WebAssembly build has no `bv`, `hsb` or `nlang` type, cannot run
  `ltlsynt`, and its `tau compile` builds no program.
* For limits on function arguments and results see
  [What is not supported](#what-is-not-supported).

# **Submitting issues**

Please submit issues at the following link: [Tau Language issues](https://github.com/IDNI/tau-lang/issues).

# **License**

Tau Language is licensed under the following terms:
[Tau Language License](https://github.com/IDNI/tau-lang/blob/main/LICENSE.md)

The packages also ship libraries and tools of other projects, each under its
own license. `NOTICE.txt`, beside `LICENSE.md` in every package, lists them,
their licenses and how Tau uses each. Every package carries their license
texts in a `licenses` folder:
`share/doc/tau/licenses` in the Linux and Windows packages, `licenses` beside
`tau` in the macOS one, `licenses` in the SDK, `tau/licenses` in the Python
wheel and `licenses` in the JavaScript package. The source of the GPL Spot
tools and of the LGPL GMP library is published with each release;
`licenses/spot/SOURCE.md` and `licenses/gmp/SOURCE.md` say where. The
Windows packages also ship the MSYS2 runtime DLLs of the Spot tools, whose
source archives the release carries too, as `licenses/spot/RUNTIME-SOURCE.md`
lists them.

# **Authors**

The Tau Language has been developed by the following authors:

* Ohad Asor
* David Castro Esteban
* Tomáš Klapka
* Lucca Tiemens

# **Contributors**

Thank you to everyone who has improved Tau through a pull request or through code shared in an issue:

- [andrei-idni](https://github.com/andrei-idni)
- [David Andel](https://github.com/madsurgeon)
- [Jme-Tau](https://github.com/Jme-Tau)
- [LEARNTAU](https://github.com/LEARNTAU)
- [m4nki](https://github.com/m4nki)
- [Mikolaj Konarski](https://github.com/Mikolaj)
- [pt7k](https://github.com/pt7k)
- [Taumorrow](https://github.com/taumorrow)
- [TheDarkLightX](https://github.com/TheDarkLightX)
