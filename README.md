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
8. [Developer infrastructure for ω-categorical synthesis](#developer-infrastructure-for-ω-categorical-synthesis)
	1. [Core synthesis algorithms](#core-synthesis-algorithms)
	2. [Supporting infrastructure](#supporting-infrastructure)
9. [The C++ API and language bindings](#the-c-api-and-language-bindings)
10. [The Theory behind the Tau Language](#the-theory-behind-the-tau-language)
11. [Known issues](#known-issues)
12. [Future work](#future-work)
13. [Submitting issues](#submitting-issues)
14. [License](#license)
15. [Authors](#authors)
16. [Contributors](#contributors)


# **Introduction**

Tau language is an expressive, decidable and executable formal software specification
language. It allows for specifying software in a declarative logical manner. Imagine
programming by writing only the tests, and automatically getting a working program
which passes all the tests, meeting the specified requirements.

Tau programs are capable of deductive reasoning over their own code and anything
else written in Tau. Specifications can hold their own conditions for change, which
is useful for control and safety as requirements can hold over time. A program can
take just a new requirement as an update, and output a specification that satisfies
the new requirement and the current specification, according to the specification’s
conditions for change.

Tau language is particularly useful for self-reasoning, controlled updates and safety,
simplified maintenance and concurrent collaborative specification.

To go to the quick start [click here](#quick-start).

To go to the installation guide [click here](#installing-the-tau-language-framework).

For viewing known issues, future work and how to submit issues, [click here](#known-issues).

For visiting the theory behind the Tau Language [click here](#the-theory-behind-the-tau-language).

See the [submitting issues](#submitting-issues) section if you want to submit a report.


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
or newer, or Clang 19 or newer (Clang 18 crashes while instantiating the tree
pack in `src/instantiate_pack.cpp`). On macOS the presets build with AppleClang,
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
as programs and links none of them. CVC5 is used only by the bitvector (`bv`)
and half-open polyhedra (`hsb`) algebras, and libcurl only by the
natural-language (`nlang`) algebra. The core language and its algorithms are
independent of CVC5.

On Ubuntu 24.04, the CI dependency set can be installed with:

```bash
./scripts/setup-ubuntu-ci-deps.sh
```

It installs Clang 19 and lld 19, which the default presets build and link with
(as `clang`, `clang++` and `ld.lld`), GCC/G++ 13 for the gcc presets, CMake,
Ninja, libcurl and, on amd64, Spot from the LRDE Debian repository. Boost,
cvc5 1.3.1 and the other libraries come from the local store described below,
and doctest `v2.4.11` is verified by SHA-256 during CMake configure. The
script installs the current packages of Ubuntu 24.04; the Linux CI builds run
in the image of the [`Dockerfile`](Dockerfile), which pins CMake 3.28.3,
GCC 13 and Clang and lld 19.1.1.

Configure keeps an `ltlsynt` of the `PATH` only when it is Spot 2.16 or later
and passes the probes of the defects that the store's patched Spot fixes. A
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
need CPython 3.14 exactly, with nanobind installed in that interpreter.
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
./dev preset release -DTAU_BAS=tau,sbf,bv         # drop qlt, qint, nlang, hsb
./dev preset release -DTAU_BAS=sbf,tau            # smallest useful pack
```

`tau` is the wrapper algebra that embeds a whole Tau spec as a value; the other
ids are base algebras, and a pack needs at least one. The default pack is every
in-tree algebra, `sbf,tau,qint,qlt,nlang,bv,hsb,str`, less the ones the target does
not support: a WebAssembly build drops `bv`, `hsb` and `nlang`, and naming one
of them there is an error. A BA's dependencies are declared in its own manifest, so
a pack without `bv` and `hsb` does not need CVC5, and one without `nlang` does
not need libcurl. Annotating a term with the type of an algebra the build does
not contain is an error that lists the types it does contain
(`<term>: the type <type> is not one of <types>`).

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
   Use `tau compile`.  Best for deployment: the program makes the moves
   `tau` makes.  When `tau` plays a finite machine of at most
   `compile-max-table-edges` edges, the synthesis happens once, at compile
   time, and the program only steps that machine.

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
own: write `run A && B`. A definition has the types its own text gives it, not those
of its calls: without `: sbf`, `flip` would be a function of type `tau`, and the call
`flip(i1[t])` a type error. The number one over `bv[8]` stands in braces, `{ 1 }:bv[8]`: a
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
program to the requested path. The program makes the moves `run` makes. When
`run` plays the finite machine of the data game's strategy, the program
carries that machine if it has at most `--compile-max-table-edges` edges (400
by default) and every constant of its atoms can be written into it (`sbf`,
`bv`, `int`, `float`, `qlt` and `qint` constants can), unless the specification revises itself through
`u` or reads itself through `this`; otherwise the program executes the embedded
specification as `run` does, and a warning says why. A program that carries the machine of `run` holds the uninterpreted
constants with the values `run` chooses before its first step, and prints them as `run`
does. When `run` builds no
program for the spec, the program carries the machine of the strategy of the
game that decides it, at any size (`--compile-max-table-edges 0` refuses it),
with a warning: a specification with semantic operators (`-`, `&&&`, `|||`) is compiled as `run` compiles it, and
the values of its uninterpreted constants are chosen in the same way and named in a warning of `gen`,
not by the program;
with no such machine, `gen` answers as `realizable` does: an
unrealizable spec is UNREALIZABLE, a decision without a verdict gives its own
error, which names its cause, and a realizable one gets an error that names
why no strategy can be played.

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
inputs and outputs are the input and output streams by name; an output whose
constraint holds for every value is 0. For example, the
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

An output whose constraint holds for every value is 0, and an input nothing
depends on is no input of the circuit. It is a correct controller, not necessarily
the one `run` executes: where the strategy leaves an output free, `run` picks it
per step, and the circuit makes it 0 where it can. An unrealizable spec has no
circuit. With `ltl-fixpoint-route off`, `ltlsynt --aiger --verify` synthesizes and checks the circuit instead, from a
formula in which each atom is a Boolean formula over the bits of its streams;
the spec's atoms must then compare bits (`=`, `!=`, `<`, `<=`, `>`, `>=` of terms with
`'`, `&`, `|`, `^`, the one-bit arithmetic, which is Boolean (`+` and `-` are `^`, `*` is
`&`), `0` and `1`), and when its verdict and the one of `realizable` differ, nothing is
written. A fixed position `x[k]` is read when the run reaches step k, as by `realizable`.
`--machine` beside `--aiger` builds no program: the circuit is written and a
warning says the option is ignored.

`tau gen --machine <spec.tau>` (also `tau compile --machine`) builds the
program from the same strategy, which it plays as a table (with
`ltl-fixpoint-route off`, `ltlsynt --verify` synthesizes and checks the machine).
The program neither synthesizes nor solves when it runs, so it needs no Spot and
no solver at start. Like the circuit, it is a controller of the spec, not
necessarily the one `run` executes: an output the machine leaves free is 0.
A spec the `--aiger` export refuses, a pack whose bit type is not `bv[1]`,
or a machine with more edges than `--compile-max-table-edges` gets the program
that follows `run`, with a warning that names the reason. `tau gen` and
`tau compile` print the warnings of a successful build, with or without
`--machine`. The tests run each machine program, on fixed and on seeded random
inputs, and check its trace against the spec
(`tests/repl/check_compile_machine.cmake`).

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
| `--machine` | play ltlsynt's verified machine of a `bv[1]` LTL spec as a table (see `tau gen --machine` above) |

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
(`tau --time-limit 120 compile spec.tau`).  A spec `run` cannot execute is
refused the same way.

Full worked example: `examples/reactive_program/` (the `Makefile` runs
`tau compile`; its `main.cpp` documents the shape of the emitted
`tau_program` class, which the library API `build_program_desc` +
`emit_program` in `src/cpp_codegen.h` produces over its `program.tau`, as
`tests/unit/test_cpp_codegen_program_desc.cpp` does to build and run it).
`examples/ask_check_again/` is a program that decides what to ask a language model next
(see [str](#str--strings-compared-for-equality)): its host runs it interpreted or compiled.

**Correctness**: synthesis produces a program whose behaviour is consistent
with the spec on every input trace.  Unrealizable specs are rejected up front.

Pointwise revision (PWR) happens before code generation: a spec already
produced by PWR can be compiled and stepped like any other realizable spec.
A spec whose tau-typed update stream `u` revises it while it runs is
executed by the program as `run` executes it, revisions included.

See the [command-line reference](#command-line-interface) for the `tau`
options.

---

To start using the Tau Language, download the latest release from the
[GitHub page](https://github.com/IDNI/tau-lang/releases/tag/v0.8.6). Once
you have downloaded and installed the executable (see the Section
[Installing the Tau Language Framework](#installing-the-tau-language-framework)), you can run
it from the command line by typing `tau`.

The programming model underlying the Tau Language is fully declarative. You
specify, possibly only very implicitly, how the current and previous inputs and
outputs are related, at each point of time. As a result, you do not write a program
in the Tau Language, but a specification which effectively represents all programs that
meet this specification. Once you run a specification, you actually run one
automatically-chosen representative program from that set.

In the scope of the Tau Language, a specification is [satisfiable](#satisfiability-and-execution),
loosely speaking, if for all inputs, at each point in time, there exist outputs,
that do not depend on future inputs while matching the specification.
Implied from this definition is that all satisfiable specifications run
indefinitely no matter what the inputs are.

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

The core idea of the Tau Language is to specify how current and previous inputs and outputs of a program
are related over time, using the first-order theory of finite and infinite atomless Boolean algebras
extended with a time dimension, represented by the natural numbers starting at 0. It was carefully crafted around being purely logical,
allowing efficient and decidable satisfiability checking, while being executable,
yielding a framework to enable program synthesis.

For example, you can write `G([t > 0] -> o1[t] & o1[t-1] & i1[t] = 0)`
which means that the current output `o1[t]`, the previous output `o1[t-1]`, and the current input `i1[t]`,
have to have an empty intersection. The set-theoretic perspective of Boolean algebra
is given by Stone's representation theorem for Boolean algebras. More concretely,
when a Tau specification is treated as a Boolean algebra element,
it can be seen as a set of all programs that admit that specification, and the Boolean
operations are the set-theoretic union/intersection and complementation.

A key feature is the ability of checking satisfiability of Tau specifications within Tau specifications
using the theory of Boolean equations and an abstraction of specifications to Boolean algebra elements.
This enables, in particular, a novel approach to software updates. A specification which is currently
executed, can take as an input an arbitrary new Tau specification, seen as an update, check if the proposed new specification is
satisfiable and incorporate the update into the existing specification using an operation we call pointwise revision.
Section [Pointwise revision](#pointwise-revision) provides a more detailed introduction to this feature and how to use it.

The following is a general introduction to using the Tau language.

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
document follow that rule (see section [Streams](#streams)). In a REPL
session a declaration of a stream, or a definition that reads it, fixes its
type for the rest of the session. The type that a command finds for an
undeclared stream lasts for the commands of its line only, so an earlier
question does not change the meaning of a later one. Each stream in the specification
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
is refused as too open, before anything is decided, run or generated: write
the `G` that was meant, as in `G(o1[t] = 0)`. (Three places do not refuse it yet:
`normalize`, a constant `{ o1[t] = 0 }:tau` and a value typed for a stream of type
`tau` read a formula with no temporal operator at all as if it stood under `always`.
Write the `always` there too.) A `G` over one conjunct does not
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
definitions => ( (function_def | predicate_def | stream_def | type_def) "." )+
semantic_spec => local_spec | "-" semantic_spec | "(" semantic_spec ")"
               | semantic_spec "&&&" semantic_spec
               | semantic_spec "|||" semantic_spec
```
where `type_def` declares an abstract data type (see
[Abstract data types](#abstract-data-types)), a `semantic_spec` combines whole
specifications with the operations of type tau, `-` the complement, `&&&`
the intersection and `|||` the union of their sets of programs, above every
operator of a formula (see
[Program-level combination of specifications](#program-level-combination-of-specifications)),
a `term` main part of type `tau` is a value: `realizable`, `sat`, `unsat`
and `valid` ask about its set of programs (`realizable` whether it has a
program), and the commands that run or print a specification (`run`,
`explain`, `tau gen`) take the specification compiled from it, whose hidden
streams are never printed,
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
[Typed widths: `overflow off`](#typed-widths-overflow-off)).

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
`G(o1[t+1] = i1[t])` is `G(o1[t] = i1[t-1])`, and its time constraints move
with it (`[t >= 2]` becomes `[t >= 3]`). The top-level `always` clauses,
whatever their bodies, move together by the furthest forward reference
among them, and each one is read from the step that delay starts at, so
each still starts at step 0 (see
[Lookback initialization](#lookback-initialization)). So does a conjunct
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
1]))` read from step 1. No `always` is read into a formula: a part
without a future operator, such as a conjunct with `S` or `T` only, is a
statement about the step it starts at, read from its own lookback and
delayed alone, not with the other conjuncts, and not at every step:
`(o1[t+1] = 1) S (o2[t+1] = 1)` is `(o1[t] = 1) S (o2[t] = 1 && [t >= 1])`
read at step 1, which is step 0 of the formula as written. So
`valid ((o1[t] = 1) S (o2[t] = 1)) <-> always ((o1[t] = 1) S (o2[t] =
1))` is `F` (the left side speaks of step 0 only), with a warning that
suggests `always`; with `always` written on both sides it is `T`. On finite traces a forward reference is not
rewritten: each comparison reads its value ahead at its own step, and a
value past the end of the trace makes it false (see
[Finite traces (LTLf)](#finite-traces-ltlf)), inside `S` and `T` too. The
semantics are those in force when a command takes the formula, not when
its line is read: a `set ltl-semantics` earlier on the same line applies,
and a definition is read under the semantics of the command that calls it.
So is a formula stored in the history as it was typed. A formula that calls a
definition is read with the call expanded, so the clause and the
definition move together, and is read as the same formula written in place
(a call of a recurrence, which has no finite text, as its bodies would be: with
`h[n](x) := H (o1[t] = x) && h[n-1](x)`, `h(0)` speaks of step 0 as `H` does):
a future operator that the call brings in leaves the conjuncts beside it
as written, statements of their own. In a specification read whole, such
as a file or a string given to the API, too.
The result of a command that rewrites a formula, such as `normalize` or `dnf`,
is the rewritten formula. A forward reference in the offsets of a recurrence
relation is refused.

Past LTL via lookback indices on io_vars (`i1[t-k]`, `o1[t-k]`) is the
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

No quantifier is left, for any type, when the formula says what the value is
at the step that chooses it. `ex x (x = {3}:bv[8] && G φ)` is `G φ` with 3 for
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

The value is found under any connective: `!`, `->`, `<-`, `<->`, `^^` and `? :` say it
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

The conjuncts of an `always` clause are split too. Each one keeps the start
of its clause, the deepest lookback the clause reads: the part gets the
tautology `x[t-k] = x[t-k]` on one of its streams. In `run`, a part without
a temporal game operator, or without an output, joins another part, since the
data game plays only parts that have both.

A conjunct that reads the step in a time constraint and no stream at a
relative step has no stream for that tautology: beside a conjunct that
reads `t-1`, `[t >= 1]` holds from the start of the clause on, and as a part
of its own it would fail at step 0. Such a conjunction is decided, and run,
whole.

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

A comparison reads values of the trace. Where one of them lies past the end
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
the atomic relation true past the end (and its negation false). So does a read
ahead inside `S`, `T`, `once` or `historically`: `G((o1[t+1] = 1) S (o2[t] = 1))`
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

On a type with an order, `<=` and `>=` are negations too, of `>` and `<`: at step 0
`o1[t-1] < 1` is false and `o1[t-1] >= 1` true.

The same holds for every operator, inside `S`, `T`, `once` and `historically`
too, and for a formula and its negation: on every trace exactly one of them
holds. So `sat always o1[t-1] = 1` is `F`, as no trace has a step before step 0.
Write `always ([t > 0] -> o1[t-1] = 1)` or `always o1[t-1*] = 1` for what is meant
from step 1 on. A warning names each plain read that is asked at a step where it
has no value and decides the answer there. Where one comparison reads several
steps outside the trace, its plain reads decide before its starred ones, and
`a <= b <= c` is the conjunction of its two comparisons. The command
[`explicit`](#reads-before-step-0-and-the-explicit-command) prints a formula with
these time constraints written out.

A constant of type tau is one value, whose specification is read over finite
traces too, wherever the constant stands. `{ G F o1[t]:sbf = 0 && G F o1[t] != 0 }:tau`
has a program over infinite traces and none over finite ones. So under
`finite` it is 0, and no stream can be equal to it and not 0:
`sat G (o2[t]:tau = { G F o1[t]:sbf = 0 && G F o1[t] != 0 }:tau && o2[t] != 0)`
is `F` (over infinite traces `T`).

A constant reads the steps before 0 as a formula does, and its statements start
at step 0 too, so `{ A }:tau & { B }:tau` is `{ A && B }:tau`. The complement
`{ F o1[t] = 0 || F o2[t-1] = 0 }:tau'` holds the programs that, on some input
sequence, keep `o1[t] != 0` from step 0 on and `o2[t] != 0` up to the last step but
one, and it is disjoint from `{ F o1[t] = 0 }:tau`. The symmetric difference
`x ^ y` (and so `x = y`) is `(x & y') | (x' & y)`, and `x = 1` is `x' = 0`.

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
formula stored in the history as it was typed, and the body of a definition,
are read again under the semantics of the command that uses them. What no
longer says how it was typed is refused there, and the message asks to type the
formula again: the result of a command, such as `normalize`, stored under
`infinite` from a formula that reads ahead or back. A `{ }` constant keeps the
constraints of the semantics it was read under: write it again after the
setting has changed. So does a definition given to the library, not to a REPL
line: register it again.

`solve` and `lgrs` look for values and not for steps: each read of a stream is a
variable there, and `solve o1[t-1] = 1` answers `o1[t-1] := 1` under both
semantics.

A call of a recurrence without an index, `r(o1[t-1])`, asks for its fixed point. Over
finite traces that is refused for a value of another step: write it
to a stream, `[t > 0] -> o2[t] = o1[t-1]`, and call `r(o2[t])`.

#### Strategy verification

A strategy ltlsynt returns is one Tau runs, and one a decision over data
relies on. Spot 2.16 to 2.16.3 can return a wrong one: for some formulas its
default construction answers REALIZABLE, which is right, with a strategy that
does not satisfy the formula. Tau runs no `ltlsynt` with that defect (see
the probes under [Realizability algorithm](#realizability-algorithm)). With
`ltl-verify-strategy true` Tau also checks each strategy against the formula
it asked for: no run of the strategy may violate it, and the strategy has a
move for every input. A run is any path through the transitions of the machine: Tau
follows every transition when it executes a strategy and reads no acceptance
condition, so the check is made on the states and transitions Tau reads from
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
first strategy that satisfies the formula is taken. When none does, ltlsynt
has answered REALIZABLE without a strategy that shows it: a warning names
the constructions whose strategy was rejected, and the command, which
decides and runs the formula from a strategy, refuses the formula, never
with UNKNOWN; with the check off the strategy of ltlsynt is used unchecked.
A decision with a route of its own still decides: the data game takes from
ltlsynt only the game arena, which Tau solves, building its own strategy,
and the self-check runs that strategy. So `realizable G(F(o1[t]:bv[1] =
1))` with `ltl-fixpoint-route off`, whose formula ltlsynt alone then decides
with the check off, answers T from
the data game when every strategy of ltlsynt fails the check; the warning
still names the constructions rejected, and no refusal is printed. `run`,
and so `gen` and `compile`, play the data game before they ask ltlsynt for
a strategy, and build the program of that formula from the game's own
strategy.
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
and needs no setting. A `run` of plain
`always` statements has no goal to reach and is solved step by step, without a
game.

It takes every temporal operator, `always` (`G`), `sometimes` (`F`), `until`
(`U`), `release` (`R`), `weak_until` (`W`), `since` (`S`), `trigger` (`T`),
`once` (`O`) and `historically` (`H`), nested in any way and under any
connective, over streams of every type:

```
# every request is answered: T
realizable G (i1[t]:bv[1] = 1 -> F (o1[t]:bv[1] = 1))

# an assumption on the inputs, and a goal under it (GR(1)): T
realizable (G F (i1[t]:bv[1] = 1)) -> (G F (o1[t]:bv[1] = 1 && i1[t]:bv[1] = 1))

# the goal without the assumption: F
realizable G F (o1[t]:bv[1] = 1 && i1[t]:bv[1] = 1)

# two goals that no single step meets, each again and again: T
realizable (G F (o1[t]:sbf = 0)) && (G F (o1[t]:sbf = 1))

# a past operator over a future one: F, o1 would have to know whether i2 is
# still to come
realizable G (o1[t]:bv[1] = 1 <-> O (i1[t]:bv[1] = 1 && F (i2[t]:bv[1] = 1)))

# a step far away costs no more than a near one: T
realizable (G ([t = 1000000] <-> o1[t]:bv[1] = 1)) && (F (o1[t]:bv[1] = 1))

# a run plays the strategy of the same game
run 6 steps (o1[t]:bv[1] = 0) until (o1[t] = 1).
```

The formula is a fixpoint formula over the current step and a few flags: what a
past operator remembers, a goal already met, an `until` still open, the
recurring goal served next. Steps between two that the formula names, all read
alike, are one step that repeats, however many there are. That gives a parity
game, which the data game of step 6 of the [Realizability
algorithm](#realizability-algorithm) plays on the streams. A goal is met as soon
as the game allows, not put off.

Over [finite traces](#finite-traces-ltlf) the game has one more choice of the
system, the step at which the trace ends.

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

The game of some formulas is large, although `ltlsynt` has them at once, and for
others it is the other way round. Nobody has to know which. Where a verdict over
infinite traces needs more than a first small amount of work, each comparison
tests one stream of its own against a constant, at the current step, and
`ltlsynt` is there, Tau starts it beside the route, and the first answer counts:

```
# if a request recurs, its grant recurs, one grant at a time. For six of them the
# game takes seconds, ltlsynt a fraction of one
realizable ((G F (i1[t]:bv[1] = 1)) -> (G F (o1[t]:bv[1] = 1))) && ((G F (i2[t]:bv[1] = 1)) -> (G F (o2[t]:bv[1] = 1))) && (G !(o1[t]:bv[1] = 1 && o2[t]:bv[1] = 1))
```

Both decide the same question, so only the time changes. A program for `run` or
`gen` always comes from the route, and is the same one every time.

The size of the game follows the formula, and deciding a temporal formula is
hard in the worst case. Where the game of a formula nested deep grows large,
Tau also tries simpler formulas, over infinite traces: a stronger one, such as
`G q` for `p R q`, that the system can win, or a weaker one, such as `F q` for
`p U q`, that it cannot. Each settles the answer, and a program for the
stronger one is a program for the formula. So is a program for the formula with an
input kept at the value that is the worst for the system, where there is one:
`G (i1[t] = 1 -> F (o1[t] = 1))` is won as `G F (o1[t] = 1)` is, whatever `i1` does.
`run` and `gen` may then use one that
does more than the formula asks, the same one every time unless a limit you set
(`memory-limit`, `bv-solve-timeout`) cuts a way of finding it short. They look for a
program that follows the inputs first, and say so when they take one that does not. No size
makes Tau give up. Only the `time-limit` and `memory-limit` you set stop a
command.

These go to the LTL pipeline of the next section, which runs `ltlsynt`:
- a formula with a temporal operator under a quantifier over data that Tau does
  not eliminate;
- a formula asked at the step of an update that reads an earlier step, by a
  fixed position or a past operator, whose value the run no longer gives;
- over finite traces, a comparison of constants of type `tau` under no temporal
  operator.

`set ltl-fixpoint-route off` (`--ltl-fixpoint-route off`,
`TAU_LTL_FIXPOINT_ROUTE=off`) sends every formula there. It serves to compare
the two. Two kinds of question are refused there, both over finite traces: a
read ahead inside `S`, `T`, `once` or `historically`, and one that needs the
values of a constant `<:c>` of infinitely many values at which a constant of type
`tau` that reads it is 0. The direct route alone answers them.

### Realizability algorithm

This section is for the formulas that the [direct fixpoint
route](#direct-fixpoint-route) leaves.

LTL(ABA) realizability uses an oracle-assisted synthesis algorithm. The steps
are numbered by what each builds on, not by when it runs: the data game of
step 6 runs before steps 4 and 5, which run only when it is undecided or has
no arena. When each atom compares a stream of its own with a constant and
takes both truth values, `ltlsynt` on the skeleton alone decides; when
`ltl-export-strategy`, `ltl-export-strategy-file`, `ltl-witness` or `explain`
asks for a strategy of its `ltlsynt` call, that call is made before the data
game too, and the verdict stays the data game's. Each verdict that steps 4
and 5 give adds 1 to the count `ltl_abstraction_decided` of the report.
Under a `time-limit` or a `memory-limit`, the data game plays on half of what
is left of each before steps 4 and 5; a game stopped there gives way to
steps 4 and 5, and is played again on all that is left when they give no
verdict. Only a stop at the limit of the command itself ends the command.
`run` plays its strategy in the same order. A run that plays the strategy of
the abstraction where the data game gives none, or takes the values of its
uninterpreted constants from that strategy, adds 1 to the count
`ltl_abstraction_strategy` of its setup report.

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

   One proposition per data subformula leaves the data to the data game and
   the oracle, and gives `ltlsynt` fewer propositions; splitting keeps the
   formula from hiding a comparison another part of it reads.

   Under every value of the option, a data quantifier `ex` or `all` over
   streams that the normalizer keeps, with no temporal operator in its
   scope, is one proposition whole, its quantifier kept inside, when its
   streams and variables are all bitvectors (`bv[1]` among them): in
   `F(all x:bv[8] (o1[t]:bv[8] * x = i1[t]:bv[8] * x))` the proposition is
   the whole quantifier. Such a proposition is never split. The data game
   (step 6) reads it on the bits of its values, those of `x` among them, and,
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
4. Spot's `ltlsynt` decides realizability of the propositional formula and
   extracts a winning Mealy strategy automaton (HOA format).
5. The **ABA oracle** (tau-lang's own quantifier-elimination engine) checks
   the strategy against the data. Each transition, and each window of
   consecutive transitions as deep as the deepest lookback, must have data
   satisfying its guards; a transition or path without such data is blocked
   and `ltlsynt` runs again. The strategy is then played against the data
   itself: at every step the environment picks the inputs after the history
   is fixed, and the system must pick outputs that satisfy the guard it
   takes (`∀i. ∃o. guard`, iterated to a fixpoint over the last values of
   every stream, which always ends; see the data game below). A losing strategy that takes a path no data realizes,
   however long, gets that path blocked. Any other loss comes from a claim
   the environment or the history decides: the formula is then solved again
   with every claim that cannot always be kept observed by a new input
   proposition (whether the data lets the system keep it now), and only
   combinations no data satisfies forbidden. That abstraction gives the
   environment choices the data may not allow, so it answers REALIZABLE
   when its strategy wins against the data and UNKNOWN otherwise. That UNKNOWN is not reached, since the data game of
   (6) decides first or the formula is refused before with its reason,
   unless the test hook `TAU_TEST_DATA_GAME_NO_FORMULAS` holds that game to
   codes (see [Options and the environment](#options-and-the-environment)).
6. The **data game** decides exactly. `ltlsynt --print-game-hoa` prints
   the parity game of the skeleton of (2), without any constraint the
   later steps add (`--algo=acd`, or `--algo=ps`, then `--algo=ds`, when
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
   proposition ranges over the bits of its variable), or has a dense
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
   takes any value of its class; a comparison may read uninterpreted
   constants, also inside a `{ }` block, as in
   `o1[t]:tau & { G(i1[t]:sbf & <:c>:sbf = 0) }:tau != 0`, and a class then
   exists under a condition on the constants, here `<:c>:sbf = 0`, which
   holds or fails for the whole play, as a comparison of constants alone
   does), or has an atomless type (`sbf`, `qint`, `hsb`, `tau`) read through
   comparisons of terms (`o1[t] = o1[t-1] | i1[t]`, `o1[t] & i1[t] != 0`),
   where at most 8 values are read together (a code then says which cells of
   the Venn diagram of those values are empty), a region is a BDD over codes of those
   values; otherwise, or when the codes take more than 1024 BDD variables,
   or when the nodes the regions still need outgrow its node limit (nodes
   no region needs any more are freed as the table fills), a region is a
   formula whose quantifiers the normalizer eliminates. The game is played
   on codes first and, when they leave it undecided, on formulas, both
   before (4) and (5). These bounds only choose the route tried first:
   when the formula regions leave the game open, the codes are built again
   without them after (4) and (5), and for the game of a program (`tau gen`
   and `tau compile`) at once, in a table only the limits bound: a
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
   constants wins a game over class codes that read them; (4) and (5) then
   keep their answer. When no game construction of `ltlsynt` gives a game
   the data game reads as an arena (a parity acceptance, moves of the two
   players in turn), the data game is not played, and (4) and (5) decide.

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

A formula is **realizable** iff its data game is won; where that game is
undecided, iff (4) succeeds and the strategy wins in (5).

**Execution (`run`)** plays the strategy of the procedure that decided the
formula. When the data game decides it, Zielonka's algorithm also yields a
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
moves it can take there name it, and at every step one that any of them
names at an earlier step. A revision of the
specification is made as in any run: the parts of the running specification
that share an output with the update are revised pointwise by it, the other
parts (the definition of the update stream among them) are kept, and the data
game is solved again for the revised specification. The game starts from the values already played when it is
won from them, and its clauses then hold from the revision step on: a
lookback reads those values, so no clause waits for a warm-up. This
holds also when the game with the warm-up of its lookbacks is lost from
the revision step: the warm-up asks no clause at a step whose lookback
reaches before the revision, so a pending `sometimes` goal that reads a
played step has no witness there, while the values already played can
give it one. An update that can depend on a step before step 0, or on a
step before the revision of a stream the run did not have, is refused (but
for some reads in past operators, see
[Pointwise revision details](#pointwise-revision-details)).
A goal of the update reads the steps the run played, as its other statements do: after
`o1 = 1`, `(F (o1[t] != o1[t-1])) && G (o1[t] = 0)` is met by the first step of the update.
It has been met then: the next update does not ask for it again. The game does not start from the
played values when a goal of the running specification could then read a step before step 0. The
revision is then decided from the revision step, as is one of a running specification with
temporal operators other than `always` and `sometimes`. A revision whose game is lost from the values already played is
skipped, and the next candidate is tried. When that game does not decide
the revision, the game with the warm-up of its lookbacks starts from the
values already played if it is won from them. In an LTL revision, a
proved loss from those values rules out the candidate. A loss in a game
that requires predicting future inputs does not prove this. When a required
lookback has no recorded value, the game restarts with its own initial
values (see [Pointwise revision](#pointwise-revision)). A step before step 0
is no such lookback: no statement depends on what it held, so an update that
looks back further than the run has played leaves every other statement in
force from the next step on.
When the game shows that the running `sometimes` goals cannot be met along
the update, they give way to it one at a time: in the order of the running
specification, each goal is kept when the revision with it and the goals
kept before it would be played, that is, its game is won, as above, from
the values already played (or, when the run has no value of a step it
reads, its game is won from the revision step and it restarts). So a goal
the update rules out,
alone or with the values already played, does not take the others with it.
A goal whose game is not won, or not decided, gives way. A choice between goals,
`(F a) || (F b)`, is one statement: it is kept as it is where the revision with it is
won, and met when one of its goals is. A revised specification whose strategy
another procedure gives as a safety formula (a `qlt` update such as
`always o1[t]:qlt = {5}:qlt`, which the algebra's own synthesis decides),
and which the game does not decide, runs as that formula from the revision
step on. A strategy with more than one state starts in its initial state at
the revision step, as one of a specification does at step 0; `reset` then
refuses, since that machine cannot start at step 0. A strategy whose past
operators need anchors at step 0, a candidate that names the state streams
of a strategy, and a compositional run, which plays strategies of the game
only, are refused with the reason. If the game refutes
every candidate, the run refuses the update. If the run cannot decide
an LTL candidate, it stops and reports the reason.
Otherwise, when the data game gives no strategy (on codes, then on formulas),
`run` executes the strategy of (4) and (5), as a safety formula
(below). A specification whose `always` part reads a fixed step, such as
`o2[0] = 0`, and which the step-by-step pipeline cannot execute, runs
through that strategy as well: the step counter of the realizability check
carries the fixed steps. The LTL formulas that the direct fixpoint route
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

No algebra keeps a propositional synthesis of its own: every formula goes to
the default abstraction and the data game described above, whose codes for
`qlt` are the order types of the window among the constants. The option
`ltl-alg` (`TAU_LTL_ALG`) is deprecated: setting `A`, `B` or `D` prints a
one-time warning. None has an effect: the default routing, whose data game
decides before `ltlsynt` is asked for the abstraction's verdict, decides
the formula. Algorithm D, the product game of the propositional game with
the order types, is removed.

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
| `ltl-refinement-rounds` | 0 | No effect: the ABA-oracle refinement rounds of one realizability check are not capped; only the time or memory limit stops them. |
| `ltl-self-check-steps` | 0 (off) | Steps of the run that checks a realizable verdict, whichever procedure gave it (off by default: it runs when asked for, with `--ltl-self-check-steps N`, `set ltl-self-check-steps N` or `TAU_LTL_SELF_CHECK_STEPS`, and in the tests, whose harness sets 64): `realizable` on every route, `sat` (the satisfiability of a specification is its realizability), and the folding of `-ψ`. The program `run` makes of the specification is run on generated inputs (`0` or `1` of each input type and, for the atomless input types (`sbf`, `qint`, `hsb`, `tau`), also values strictly between 0 and 1, chosen deterministically from the same fixed seed). A top-level clause the run violates, a run that stops before its last step (a step with no solution, say), or a program the check cannot build makes the answer an internal error: Tau contradicts itself, since the program the verdict promises does not keep the specification, and the error asks for a bug report. One program that cannot be built is no finding: that of a verdict decided part by part, on the parts of a conjunction that share no output, which `run` refuses (an unsupported operation): as a program it cannot express, or as a game whose strategy fails `ltl-verify-strategy` with every construction of ltlsynt. The program of each part is then run instead; with no finding in any, the verdict stands, and a warning says that `run` refuses the program of the whole. A time or memory limit met during the check (`nlang-http-timeout` among them) gives that limit's own error. A program or setting the run needs that is missing or not set up here (`ltlsynt`, the key of the nlang oracle) is no finding either: the verdict stands, and a warning says that it was not checked, or on which steps it was, and what was missing. The run plays the strategy of the verdict's data game, without solving that game again. The game builds that strategy after its verdict, so building it changes no verdict: a strategy that does not fit (the node table of the codes, the budget of a bitvector question) leaves the verdict as it is, the check does not run, and a warning says what stopped it. A game won on formulas that keep their quantifiers gives its strategy over bitvectors, played online. A T that is the satisfiability of a specification that reads no input, taken when the LTL pipeline gives no verdict (`realizable F(o1[t]:bv[1] = 1 && all x:bv[8] (x * <:c>:bv[8] = {0}:bv[8]))`, whose quantifier reads an uninterpreted constant), rests on no strategy: `run` may have no program for it, and a program that cannot be built is no contradiction of a right T, so the verdict stands, the check does not run, and a warning says so. `sat` of such a formula answers the same way; a T of `sat` that the LTL pipeline gives is checked as `realizable` checks it. A program `run` does not build because it refutes the specification (it is unsat, or unrealizable) still makes the answer the internal error. Any other strategy is synthesized again by the interpreter of the run. A formula that looks back as many steps as the check runs, or more, is not checked: the clause that reads that far starts after the last step. The check then builds no program, and a warning names the lookback, the steps and this option (`sat F([t >= 800] && o1[t-800]:bv[1] = 1)` looks 800 steps back; `set ltl-self-check-steps 801` checks it). Nor is a formula that reads a stream at a fixed step before step 0, which `run` refuses and only the zero test of a constant of type tau decides: the check builds no program, and a warning says so. 0 = no check. |
| `ltl-compositional` | off | Decide and run the parts of a conjunction that share no output each for itself (see [Compositional synthesis](#compositional-synthesis)). Without it, `realizable` and `sat` still decide part by part, and `run` plays the parts of a conjunction that reads more than 8 stream positions or a stream of type `qlt`. |
| `overflow-warnings` | on | Warn after a realizability check where a run reaches an operation without an exact value (see [Overflow warnings](#overflow-warnings)). |
| `ltl-window-max-paths` | 0 | No effect: the strategy paths the multi-step window oracle examines per check are not capped; only the time or memory limit stops it. |
| `program-set-max-disjuncts` | 64 | Intersections a specification with `|||` (or a term of type tau with `\|`) is decided as, one by one: `(A \|\|\| B) &&& C` is nonempty when `A &&& C` or `B &&& C` is. An expression with more intersections is decided as one specification (0 = never split). |
| `max-consistency-subsets` | 0 | No effect: the k-ary consistency subset checks per proposition group in LTL(ABA) synthesis are not capped; only the time or memory limit stops them. |
| `max-cover-products` | 0 | No effect: the ABA oracle's mixed-type coverage expansion is not capped; only the time or memory limit stops it. |
| `ltl-max-observations` | 0 | No effect: the observation props whose impossible joint values the synthesis skeleton assumes away are not capped, however many there are; only the time or memory limit stops the feasibility checks. |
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
| `ltl-safety-route` | `fixpoints` | `fixpoints` or `game`: how `sat` decides a formula the safety pipeline can take (no temporal operator beyond un-nested `always` and `sometimes`), where `ltl-fixpoint-route` leaves it. `fixpoints`: by the Tau fixpoints, the game deciding only what they leave open; `game`: by the game, as every other temporal formula, the fixpoints deciding only what it leaves open and a formula without streams (needs ltlsynt; without it the fixpoints decide). Any other word is an error. |
| `ltl-fixpoint-route` | true | Decide and run a temporal formula by the game of its direct fixpoint reduction where it has one, without needing `ltlsynt`. Off, every formula goes through the LTL pipeline (see [Direct fixpoint route](#direct-fixpoint-route)). |
| `ltl-falling-quantity` | false | End the game of a quantity that only falls or only grows, such as `o1[t] < o1[t-1]`, in one step instead of one for each of its values. |
| `program-set-route` | `streams` | `streams`, `runs` or `both`: how an expression over values of type `tau` is found empty or not. `streams`: by one specification with hidden streams that predict the inputs a complement is broken on, or as with `runs` where only `ltlsynt` could decide that specification; `runs`: by one game on the runs of its specifications, without hidden streams and without `ltlsynt`, the other way deciding what it leaves open; `both`: each way, a difference being an internal error (see [Program-level combination of specifications](#program-level-combination-of-specifications)). |
| `compile-max-table-edges` | 400 | Edges of a Mealy view `tau gen` / `tau compile` carries as a table, and of a `--machine` table. A larger strategy is solved as the program runs (0 = never a table). |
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
its answer is written and before the next line is read. A tau in which a
command reached a limit ends without destroying the store it built, so that
it ends as soon as its output is written. A failed allocation counts
as reaching the memory limit; with no limit set the command answers
`the machine ran out of memory` instead, since no limit was reached. The
memory limit bounds what a command adds, not what tau holds: tau does not give back all the
memory a command took, and a limit on the whole would refuse every later
command. So over a session tau may come to hold more than the limit, each
command adding at most the limit to it.

A command is:

- a REPL command. `get`, `set`, `help`, `version`, `enable`, `disable`,
  `toggle`, `reset`, `clear`, `quit`, `stop`, `memory`, `defs`
  and `history` (with their forms that print one entry) are not bounded;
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
tabulate at most 4096 value combinations for one comparison; past any of
these the game is played
on formulas instead, a change of route that never ends the game: when the
formulas leave it open, its codes are built again with none of these
bounds, and only the limits end them. The
strategy of a decided game is built after its verdict, on the same table:
moves that do not fit it are read on the formulas, then on the formulas that
keep their quantifiers where bitvectors give their moves, then on the codes
built again with none of these bounds; when the memory limit stops those the
verdict stands without a strategy. Under a
memory limit that leaves less room the table is smaller, and if the codes
built again fill it the answer is `memory limit reached`. The game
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
text or the table says otherwise. Three variables belong to no option, all
hooks of the tests: `TAU_TEST_DATA_GAME_MAX_NODES` caps the node table of
the data game (0, the default, leaves the table its own caps), and a value
that is no count is an error too; `TAU_TEST_DATA_GAME_NO_FORMULAS=1` plays
the data game on codes alone, so a game they leave undecided goes to the
abstraction, and a value other than `0` or `1` is an error;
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
under [the command line options](#tau--interpreter-and-repl). The tau algebra
uses the prefix `ba-`: `ba-component-factoring` and `ba-decision-pins`.
`qlt-t3-cap` reads `TAU_QLT_T3_CAP`, and `bv-blastdepth` reads
`TAU_BV_BLASTDEPTH`, by the same rule.

The limits of the engine:

| Option | Default |
|--------|---------|
| `spec-size-warn` | 0 (off) |
| `revision-history-steps` | 32 (0 = every step) |
| `revision-by-rule` | off |
| `block-max-splits` | 0 (unlimited). Has no effect. |
| `block-max-rounds` | 0 (unlimited). Has no effect. |
| `ba-decision-pins` | 4096 (0 = none) |
| `cqe-max-clauses` | 0 (unlimited). Has no effect. |
| `lgrs-max-vars` | 8 |
| `block-squeeze-cap` | 64 (0 = unlimited). Has no effect. |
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
hold any characters. Empty quotes clear the
option: `set nlang-model ""` goes back to the default.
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

**Execution**: when the interpreter pipeline is given a realizable LTL formula
that the data game does not decide,
`ltl_to_safety_formula_full` converts the winning Mealy strategy to an executable
`G(φ)` formula.  Single-state strategies (common for F, G(F), R, W) use the
self-loop guard directly.  Multi-state strategies are encoded using auxiliary
output variables (`o__ltl_ms0__`, `o__ltl_ms1__`, …) that hold the state in
binary, ⌈log₂ k⌉ of them for k states.  An encoding deeper than 2048 tree
nodes, or with a conjunction or disjunction of more than 1024 operands, is
refused with an error that names its size rather than risk the stack; the
self-check of a realizable verdict then says that it did not run. It says so too for a
set of programs that reads `this`, whose program has no text of its own to give for it.

### Operator precedence

Tau reads temporal formulas as Spot does. The prefix operators bind
tightest, the binary temporal operators come next, and the propositional
connectives bind loosest:

```
!, F, G, O, H  >  U, R, W, S, T  >  &&  >  ^^  >  ||  >  <->  >  <-  >  ->  >  ex  >  all  >  ?:
```

The [semantic operators](#semantic-operators) stand above all of these and bind
loosest, `-` before `&&&` before `|||`: `-a && b` is `-(a && b)`.

So `G a && b` is `(G a) && b`, `G a -> b` is `(G a) -> b`, `!a U b` is
`(!a) U b`, `G a U b` is `(G a) U b`, and `a U b && c` is `(a U b) && c`.
`G(A) && F(B)` is the conjunction of `G(A)` and `F(B)`. Write `G(a && b)` to
apply `G` to a conjunction.

`U`, `R`, `W`, `S` and `T` share one level and group to the right:
`a U b U c` is `a U (b U c)`, and `a R b U c` is `a R (b U c)`. The printer
always parenthesises a binary temporal operand of a binary temporal operator.

### Multi-type LTL formulas

Different LTL sub-formulas may use different BA types (for example tau, sbf
and bv), but each *atomic formula* must use exactly one type.  Variables of different types must
be given different stream names (e.g. `o1:tau` and `o2:sbf`).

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

### Lookback initialization

Every statement of a specification starts at step 0: the formula that
`sat`, `unsat`, `valid`, `realizable`, `unrealizable`,
`unrealizable_core`, `explain`, `run` or `ltl` (which prints the verdict
of `realizable`) takes, and the main formula of a spec file, is asked from
step 0 on, each `always`, `sometimes` and `until` statement and each
fixed position alike. So is the formula such a command takes through a
history reference (`sat %1`) or a call written alone (`sat p()`). An
entry typed as a formula alone stands for that formula as it was typed,
not for the stored tree, whose reads ahead are already moved back, alone
and inside a formula. An entry that a command stored as its result
(`n`, `dnf`, `subst`, `select` and the others) is decided, run, or used
inside a formula that is decided or run over infinite traces only when
neither the result nor the formulas it was derived from, through the
entries it names, read at a relative step other than `t`: a read ahead
`x[t+k]` or back `x[t-k]` (also in a definition called there) refuses
it, and so does a formula typed alone that names such an entry; type the
formula again instead. A `T` or `F` such a command stored is refused
alike: `n` may fold to `F` a formula that reads back and that the rule
below does not decide. Over infinite traces such an
entry is refused in a value a run reads too, and in a definition, even one
that nothing decides or runs. The verdict `T` or `F` that `sat`, `unsat`,
`valid`, `realizable` or `unrealizable` stored was decided from step 0
already and is never refused. Over finite traces nothing is refused, and
nor is one under a semantic operator (`-`, `&&&`, `|||`) of a
formula decided or run: each operand is a set of programs that keeps its
own start (see "Program-level combination of specifications"). Listing or
printing an entry is never refused. A read `x[t-k]` at a step `t < k` reads a step before
step 0, which does not exist: a *missing sample*. The rule for it: each
comparison as written gets, at each step where it reads a missing sample,
one truth value of its own, the same wherever a temporal operator visits
that step. A specification is accepted when no choice of these values
changes its truth on any trace, and its verdict is then the one all
choices give. Otherwise it is rejected, naming a read. Over infinite
traces the interpreter decides this rule for the shapes below and refuses
the others as not supported yet, also beside a capture; it gives no
verdict there that the rule does not give. Over finite traces no choice is
left: each comparison says itself whether the step it reads exists (see
[Finite traces (LTLf)](#finite-traces-ltlf)).

1. **A read under a time constraint.** `always ([t > 0] -> o1[t] = o1[t-1])`
   reads `o1[t-1]` only from step 1 on, so no choice matters there. Such a
   statement starts at step 0 like any other, and so do the statements
   beside it: `(always ([t > 0] -> o1[t] = o1[t-1])) && (always o2[t] = 0)
   && o2[0] = 1` is unsatisfiable, since `always o2[t] = 0` holds at step 0.
2. **`always` and `sometimes` over a formula without temporal operators.**
   At each step before the deepest lookback of the formula, the statement
   is read at that fixed step. A comparison that reads before step 0 there
   must drop out by the time constraints around it; otherwise the formula
   is refused, naming the read and the step. `always o1[t] = o1[t-1]` is
   refused: at step 0 its truth depends on the value chosen for
   `o1[t-1]`. Write `always ([t > 0] -> o1[t] = o1[t-1])`, or the forward
   form `always o1[t+1] = o1[t]`. A formula whose deepest lookback is more
   than 16384 steps is refused before any step is written out (`sat always
   o1[t+1073741823]:bv[1] = o1[t-1073741823]:bv[1]` too, time constraint
   or not), and so is one whose last step written out, the lookback less 1
   plus the furthest forward read, is past the last time point Tau
   represents.
3. **`always sometimes` and `sometimes always`** over a formula without
   temporal operators are accepted with any read in it: on infinite traces
   neither depends on finitely many steps. So
   `(always o1[t+1] = 1) && (always sometimes o2[t-2] = 0) && o1[2] = 0` is
   unsatisfiable: the first statement asks `o1[2] = 1` at step 1.
4. **A fixed position**, such as `o3[0] = o1[0]`, holds at the step it names.
5. **A formula with `t` outside every temporal operator** is not read at
   all: such a command refuses it as too open ("Time t occurs outside a
   temporal operator"), before the start at step 0 reads it, with or
   without a read back. So `o1[t]:bv[8] = o1[t-1] + {1} && o1[0] = 0` and
   `([t > 0] -> o1[t]:bv[8] = o1[t-1] + {1}) && o1[0] = 0` are both refused; write
   `(always ([t > 0] -> o1[t]:bv[8] = o1[t-1] + {1})) && o1[0] = 0`. (A bare `1`
   over a bit vector is all ones, so `o1[t-1] + 1` would count down, see
   [`0` and `1` in bitvectors](#0-and-1-in-bitvectors).)
6. **Negation, implication and equivalence around statements.** Before
   the shapes above are read, the Boolean structure above the temporal
   statements is put in negation normal form: `!always B` is
   `sometimes !B`, `!sometimes B` is `always !B`, `a -> b` is `!a || b`,
   `a <-> b` is `(a && b) || (!a && !b)`, `^` and `?:` likewise, and `!!a`
   is `a`. Each statement then occurs positively, and is read by the
   shapes above where it stands. A `sometimes` statement under an `||`
   takes the fixed steps up to the deepest lookback of the whole formula.
   So `valid (always ([t > 0] -> o1[t] = o1[t-1])) <-> !(sometimes ([t > 0]
   && o1[t] != o1[t-1]))` is `T`.
7. **A missing sample in `sat`, `unsat` and `valid`.** A comparison that
   still reads a missing sample at a fixed step after the folding of 2,
   where it is read under `!`, `&&`, `||`, `->` or a quantifier,
   keeps a truth value of its own there. The command fixes it to the
   value that makes the formula strongest (`valid`) or weakest (`sat`,
   `unsat`), and accepts only the verdict that then holds for every
   choice: `T` for `valid` and `unsat`, `F` for `sat`. Any other verdict
   is refused, naming every read left open. So `valid (always (o2[t] = 1 && o1[t-2] =
   o1[t-2])) -> (always o2[t] = 1)` is `T`: on every trace, whatever
   `o1[t-2] = o1[t-2]` reads at steps 0 and 1, either `o2` is 1 at every
   step or the antecedent fails. `sat !(always o1[t] = o1[t-1])` is
   refused: on a constant trace it holds exactly when the value chosen
   for `o1[t-1]` at step 0 makes the comparison false. `valid (always
   o1[t-1] = 0) -> o2[0] = 1` is refused too. The other commands, and a
   formula taken through a history reference, refuse such a read as 2
   says.
8. **Any other temporal statement beside a read back**: an `until`,
   `release` or `weak_until`, a past operator, and temporal operators over
   each other, also under a negation. The steps before the deepest lookback
   of the formula are written out as in 2, and each operator goes on from
   there. So a request that is answered at some later step may stand beside
   a stream that remembers the step before: `realizable (always (i1[t] = 1
   -> (sometimes o1[t] = 1))) && (always ([t > 0] -> o2[t] = o1[t-1]))` is
   `T`. A comparison that reads before step 0 must drop out as in 2, and is
   read as in 7 by `sat`, `unsat` and `valid`: `realizable
   (o1[t-1] = 1) until (o2[t] = 1)` is refused, since at step 0 it depends
   on the value chosen for `o1[t-1]`, and `realizable ([t > 0] && o1[t-1] =
   1) until (o2[t] = 1)` is `T`. Over `always sometimes` and `sometimes
   always` with any formula in them, 3 applies.
9. **A call of a definition** is short for its body, and starts as the body
   does: with `rules() := always ([t > 0] -> o1[t] = o1[t-1])`, the answer to
   `valid rules() -> (always o1[t] = o1[0])` is the one of the formula with
   the body in place of `rules()`, and
   `p(x) := o1[t-1] = x. sat (G ([t > 0] -> p(0))) && o1[0] = 1` is `F`. So does
   a recurrence called at an index, as `c[2](0)`.
10. **Refused as not supported yet** beside a read back: a quantifier with a
   temporal operator in its scope whose value no step names, and a call whose body
   reads a stream at a relative step or holds a time constraint, where the
   call asks for the fixpoint of a recurrence (it has no index), or a
   definition is called at other types than it was defined with. Write such calls
   out.

A forward read does not change the start. The `always` statements of a
formula are read later together, by the furthest forward read among them,
whatever their bodies, so each still starts at step 0:
`(always o1[t] = 0) && o1[0] = 1 && (always ((o2[t+1] = 1) since (o3[t] = 1)))`
is unsatisfiable.

The statements of a `{ }` constant start at step 0 too, so `{ A && B }:tau` and
`{ A }:tau & { B }:tau` are one set of programs: with
`always ([t > 0] -> o1[t] = o1[t-1])` as `A` and `always o3[t] = 1` as `B`
both ask `o3[0] = 1`. Where a constant reads a step before step 0 and no time
constraint covers the read, it is not refused: at step 0 `o1[t-1]` is `o1[-1]`,
a value of the past, as it is when the constant names that step. So a
constant asks at step 0 what it asks at every later step:

```
valid { always o1[t] = o1[t-1] }:tau <= { o1[0] = o1[-1] }:tau                       T
valid { always o1[t] = o1[t-1] }:tau & { o1[-1] = 1 }:tau <= { o1[0] = 1 }:tau       T
valid { always o1[t] = o1[t-1] }:tau = { always ([t > 0] -> o1[t] = o1[t-1]) }:tau   F
valid { always o1[t] = 1 }:tau <= { always o1[t] = o1[t-1] }:tau                     F
```

The last two are F for one reason: after a past with `o1[-1] = 0`, a program that
writes 1 at step 0 is in the one constant and not in the other. Two constants
are equal when they hold the same programs for every past, and `<=` is inclusion for
every past. The past is one for all the constants of a question, inputs
included. How a constant is written makes no difference: equivalent bodies give equal
constants, and `{ A && B }:tau` is `{ A }:tau & { B }:tau`. A union of statements inside one constant is
compared side by side, in a limited number of steps. Constants of many unions can use them up;
they are then decided as any other expression is, which can take long or end without a verdict, and
is never answered wrongly for that reason. A constant that reads
back beside a quantifier around a temporal operator is refused, unless its normal
form is without that quantifier, as it is for a type of finitely many values, or one
value of its variable serves every step. A formula that
calls a definition with a read back is refused where 10 above says so, and the first steps of an
update are described in [Pointwise revision](#pointwise-revision).
`run` follows infinite traces only: under
`ltl-semantics finite` it refuses the specification (see
[Finite traces (LTLf)](#finite-traces-ltlf)); a `run` with `ltl-semantics infinite` in force
reads its formula as a decision over infinite traces does, also a
history entry stored under finite semantics. A formula that reads back beside a capture is
refused. A term of type tau is decided and run as the specification
compiled from its set of programs (`realizable { always o1[t] = i1[t] }:tau`
asks whether that set has a program; see
[Program-level combination of
specifications](#program-level-combination-of-specifications)). The zero
test of a constant reads a stream before step 0, named by its step or reached
by a read such as `o1[t-1]`, as a value of the past the system chooses (`{ always o2[t] = 1 && i1[-1] = 1 }:tau = 0`
is F), and so does a constant compared inside a formula.
A specification with semantic operators, like a term of type tau, keeps the start of each of its operands (see
[Program-level combination of
specifications](#program-level-combination-of-specifications)).

A warning names a time constraint that holds at no step, such as `[t < 0]`, since
it then has no effect.

### Known LTL limitations

- **Data quantifiers under temporal operators**: an `ex` or `all` over streams
  under a temporal operator that the normalizer does not eliminate is one
  proposition of the skeleton when its streams and variables are all
  bitvectors and no temporal operator is in its scope (see
  [Realizability algorithm](#realizability-algorithm)):
  `realizable F(all x:bv[8] (o1[t]:bv[8] * x = i1[t]:bv[8] * x))` is T, as
  `o1[t] = i1[t]` meets it. One with a temporal operator in its scope is
  moved under that operator, replaced by the value the formula names (under any
  connective, and in each of its cases), decided
  for both truth values of a part that does not read its variable (as in
  `G(ex x:sbf (o1[t]:sbf = x <-> F(o3[t]:sbf = 0)))`), or
  expanded over the values of a `bv[n]`
  variable (see [Semantics](#semantics)), and is then decided. Over any other
  type (`qlt`, `sbf`, `tau`, ...), with a temporal operator in its scope
  where none of this applies (`G(all x:sbf F(o1[t]:sbf = x))`), it has no
  proposition, and where none of the rules below settles the formula either no verdict
  is given: the command says that no rule decides this quantifier around a temporal
  operator. The formula has a meaning, and
  such a quantifier keeps it (under an `always` it may pick a fresh value at each step).
  But no procedure decides every formula of this kind. `G(all x (o1[t] = x -> A))`, where
  A compares `x` with later values, is the freeze quantifier of temporal logic over data
  words, whose satisfiability is undecidable over infinite words (Demri and Lazić, [LTL
  with the Freeze Quantifier and Register Automata](https://arxiv.org/abs/cs/0610027)).
  So there are rules for some of these formulas, and for the others the report stands
  in for a verdict, so that no wrong answer is given.
  With `ltl-fixpoint-route off` a quantifier that has no temporal operator in its scope
  has no proposition either where it reads an uninterpreted constant or, over finite
  traces, an earlier step. The message names the option: with the direct route on such a
  formula is answered.
  These rules settle a formula with such a quantifier:
  - The answer does not depend on the quantifier.
    `sat always (o2[t]:sbf = 0 || (all x:sbf sometimes o1[t]:sbf = x))`
    is `T`, since a program with `o2 = 0` meets it whatever the quantifier says, and
    `run` plays that program.
    `sat (always (all x:sbf sometimes o1[t]:sbf = x)) && (always o1[t+1]:sbf = 0) && o1[3]:sbf = 1`
    is `F`, since the other two parts contradict each other.
  - One value of the variable is as good as any other at every step, whatever the
    streams are: `realizable ex n:sbf always (o1[t]:sbf | n) = 1` is `T`.
  - The value is the first move of a player. Where a program can name a value for `ex` at
    step 0 and keep to it, the answer is `T`, and `run` plays that program:
    `realizable ex x:sbf always (o1[t]:sbf = x | i1[t]:sbf)`. Where the inputs can name a
    value for `all` at step 0 that no program can meet, it is `F`:
    `realizable G(all x:sbf F(i1[t]:sbf = x))`, and
    `realizable (all x:sbf sometimes o1[t]:sbf = x) && (always o1[t]:sbf = 0)`. Without
    inputs an `ex` outside every temporal operator goes away so: the answer is the one of
    its scope with an output of step 0 for the variable.
  - No `always` carries a value from one step to the next and there is no input:
    `realizable all x:sbf sometimes o1[t]:sbf = x` is `T`, since the values of a type can be
    written one after the other. `run` has no program for it, which would need a memory
    without an end.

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
  or above it where the formula reads it negated. So `run` plays
  `(o1[t] = 1) W (O (F (i1[t] = 1)))`, met by o1 = 1 forever, and, as an
  update, `G((o2[t] = 1) || !O((i2[t-1] = 1) && G(i3[t] = 0)))`, met by
  o2 = 1 forever. A loss of the tester as an output proves nothing, so
  neither `ltl-witness` nor `explain` shows that game's counter-strategy.
  Where it loses, `run` plays the game of the hidden tester: the tester is
  the environment's, fixed by its definition, and the system does not see
  it, so the strategy reads only the streams. This is the game that decides
  where the formula reads the operator both ways, under `<->`, `^` or a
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
  split repeats its latches and the testers of `S` and `T` for each value:
  `ltlsynt` can take minutes on a 2-bit one, where the held copy takes
  about a second, which is why infinite traces never split.
- **No `X` operator**: `X` is not a keyword. In `G(X o1[t] = 1)` it is read
  as a variable `X` conjoined with `o1[t]`, and a warning says so (the same
  for `Y`); a specification command then refuses the free variable `X`. A next-step
  condition is a forward index, `o1[t+1]` (see [Grammar](#grammar)).
- **Finite traces decide only**: `ltl-semantics finite` reads a specification
  over the finite traces of LTLf for `sat`, `unsat`, `valid`, `realizable` and
  `unrealizable`; `run`, `gen`, `gen --aiger` refuse it, and a
  realizable verdict is not checked by the `ltl-self-check-steps` run.
- **`u` and `this` in a decision**: `sat`, `realizable` and the test whether
  a `:tau` constant is 0 (`{ ... }:tau = 0`) read `u` as an output stream
  and `this` as an input stream of type `tau`, as any other stream: they ask
  whether outputs, `u` among them, can be chosen for every input, `this`
  among them. They do not follow the revisions `run` makes with what `u`
  carries, and they do not put into `this` the specification that runs (see
  [Pointwise revision](#pointwise-revision)). So
  `{always (this[t]:tau = 0)}:tau = 0` is T, since no output makes every
  input 0, and `{always (u[t]:tau = 0)}:tau = 0` is F, since 0 can be
  written to `u`. No complete procedure is known for a decision that does
  follow the revisions: a specification that revises itself through `u` can
  carry out an unbounded computation. That is a known gap, kept as research.
- **Nesting depth**: the parser shapes a parse tree with a stack frame per
  level, so an input whose parse tree, before the parser shapes it, has more
  levels than the stack of the thread that reads it holds is refused with a
  parse error that says it is nested too deeply and names the limit, before
  it overflows the stack.  The limit follows the stack that thread has left
  (`parse_tree_max_depth()` in `src/parse_tree_depth.h`): half of it, at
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

A specification can read steps before step 0. Then it has one such set for each
past, a past being the values of the streams before step 0, and one past is meant
throughout an expression: `x = y`, `x <= y`, `x = 0` and `x = 1` say what the table
says for every past (see [Lookback initialization](#lookback-initialization)).

Between specifications the same operations are written `-`, `&&&` and `|||`
(see [Semantic operators](#semantic-operators)): `{ S1 }:tau | { S2 }:tau`
is `{ S1 ||| S2 }:tau`, `{ S1 }:tau & { S2 }:tau` is `{ S1 &&& S2 }:tau`, and
`{ S }:tau'` is `{ -S }:tau`.

The connectives of formulas, `!`, `&&`, `||`, and the temporal operators,
keep their meaning inside a specification, and so inside the braces of a
constant. They act on each trace, and the operations of type tau act on
whole programs, so `{ S1 }:tau | { S2 }:tau` and `{ S1 || S2 }:tau` are
different elements. A program is in the first when it realizes `S1` or
realizes `S2`. It is in the second when on each input sequence it satisfies
one of them, and the inputs may decide which. No program keeps the input
`i1` at 0 whatever the environment does, and no program makes it nonzero at
some step either, so `{ always i1[t]:bv[1] = 0 }:tau` and
`{ sometimes i1[t]:bv[1] != 0 }:tau` are both 0 and their join
`{ always i1[t]:bv[1] = 0 }:tau | { sometimes i1[t]:bv[1] != 0 }:tau` is 0.
Every trace satisfies the disjunction
`{ (always i1[t]:bv[1] = 0) || (sometimes i1[t]:bv[1] != 0) }:tau`, which
is therefore 1.

The complement is not the negation either. `{ S }:tau'` holds every program
that breaks `S` on some input sequence, while `{ !S }:tau` holds the programs
that break `S` on every input sequence. `{ always i1[t]:bv[1] = 0 }:tau'` is
1: the environment can raise `i1` whatever the program does. Its negation
`{ sometimes i1[t]:bv[1] != 0 }:tau` is 0.
`{ always o1[t]:sbf = i1[t]:sbf }:tau'` holds every program that does not
copy `i1` to `o1`, and among them the program that always outputs 0. That
program is not in `{ sometimes o1[t]:sbf != i1[t]:sbf }:tau`, because on
the input that stays 0 it never mismatches.

For `&` the two readings agree: a program realizes `S1 && S2` exactly when
it realizes `S1` and realizes `S2`, so `{ S1 }:tau & { S2 }:tau` is
`{ S1 && S2 }:tau`.
`{ always o1[t]:sbf = 0 }:tau &
{ always o1[t]:sbf = 1 }:tau = 0` is `T`.

The zero of type tau is unrealizability: `{ S }:tau = 0` says that no
program realizes `S`. Realizability does not fit the operations of formulas.
The two constants above are each 0, yet their disjunction is not, and in a
Boolean algebra the join of two zeros is zero. Each of them is also the
negation of the other, so if `!` were the complement, an element and its
complement would both be 0, and 0 would be 1. With the formula operations
and this zero, tau values are no Boolean algebra. Whether a specification is
realizable depends only on its set of programs, and sets of programs under
union, intersection and complement are a Boolean algebra by construction.
The set of every specification is again such a set, written with `-`, `&&&`
and `|||`. So the operations of type tau are the operations on sets, and
the laws of Boolean algebras hold for tau values with `'`, `&` and `|` as
defined here. Normalization, `solve` and quantifier elimination over type
tau use them.

`x = y` says that the same programs realize both:
`{ always o1[t]:sbf = i1[t]:sbf }:tau = { always o1[t]:sbf = 0 }:tau` is
`F`, since the copier realizes the first only. `x = 1` says that every
program realizes `x`, that is, that its specification is valid (see `valid`
under [Satisfiability](#satisfiability)): `{ always (i1[t]:sbf = 0 ||
o1[t]:sbf = 1) }:tau = 1` is `F`, as `valid always (i1[t]:sbf = 0 ||
o1[t]:sbf = 1)` is, because the program that always outputs 0 breaks it
when the input is 1. `{ sometimes i1[t]:bv[1] = 1 }:tau` is 0 and is not 1.

`realizable`, `sat`, `unsat`, `valid`, `unrealizable`, `unrealizable_core`
and `ltl` accept a term of type tau and ask about its set. `realizable x`
and `sat x` ask whether some program is in `x`, that is, `x != 0`;
`unrealizable x` and `unsat x` ask `x = 0`; `valid x` asks `x = 1`. So
`realizable { A }:tau & { B }:tau'`, `sat { A }:tau & { B }:tau' != 0` and
`realizable A &&& -B` all ask whether some program realizes `A` and not `B`:
`sat { always o1[t]:sbf = i1[t]:sbf }:tau & { always o1[t]:sbf = 0 }:tau' != 0`
is `T`, because the copier is no constant-zero program.

Braces around a term of type tau, `{{ S }}` or `{ { S }:tau }`, made a set
of programs in earlier versions. They are now a syntax error, with a hint to
write `{ S }:tau`, because the value `{ S }:tau` is itself that set. A
constant may still hold a comparison of constants inside its formula, as in
`{ { ex x ex y ex z (x & y | z) = 0 }:tau = 0 }:tau` (see
[Constants](#constants)).

A constant applies the definitions it holds first, then those of the
specification it is written in (also from the body of another definition
there), then those of the session. In
`g(x:sbf) := x = 0. { always g(o1[t]:sbf) }:tau != 0.` the constant is
`{ always o1[t]:sbf = 0 }:tau`. A redefinition changes the value from then on.

Before its first step, a program chooses the value of each stream that a
constant reads before step 0, inputs included, by a fixed step (`i1[-1]`) or by
a read back (`i1[t-1]` at step 0). So
`{ always (o2[t]:sbf = 1 && i1[-1]:sbf = 1) }:tau` is not 0. The choice is one
for all the constants of an expression, and `run` makes it once, before the
first input: `run { always (o1[t] = o1[t-1] && o3[t] = o1[t-1]) }:tau` plays the
same value on both streams from step 0 on. A
specification is anchored at step 0 and refuses such a read (see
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
program is. `run`, `ltl` and `explain` take the expression as they take
the set it stands for. Two expressions hold the same programs when the one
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
specification adds a few hidden carrier inputs `w_ps_u<j>`, which fix the
universe of inputs the complements are read over. A run feeds them and never
prints them. A program is outside `{ S }:tau` as soon as one input sequence
makes it break `S`. A program is in `x | y` when it is in one of the two for every
input, which the disjunction of the specifications does not say: the
disjunction lets the program pick a side after reading the inputs. For that
reason the complement and the union of sets that read an input are compiled
rather than rewritten. A complement gets one hidden output per input
stream, the prediction `w_ps<n>_d_<input>`, and the clause "if the inputs
follow the predictions from the value chosen before step 0 on, `S` fails".
A union gets one hidden output `w_ps<n>_b`, constant from before step 0,
that selects the side whose clauses hold. The compiled specification is
realizable exactly when the set has a program, and that is how `sat`,
`valid`, `realizable` and the comparisons of tau values decide it. These
hidden streams belong to the system. A specification may not name them,
`ltl` names them first so that its trace can be read, and a run solves them
at every step and never prints them. The lags they are read with give no
clause a warm-up, since the system chose those values before the step. Two
values are equal when the same programs are in both for every past, whatever hidden
streams their compilations add: equality holds up to the hidden streams.

With `set program-set-route runs` the same questions are answered without
hidden streams and without `ltlsynt`. A program of `A &&& -C1 &&& -C2` exists
exactly when `A` is realizable and, for each complement on its own, some run
that a program of `A` can make breaks it. So Tau plays the game of `A` once,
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
earlier step beside an input. With `both`, each way answers whether an
expression is empty, and a difference is an internal error; the values of a
constant for which it is empty are then found as with `streams`. A run,
`explain` and `tau gen` always use the compiled specification, since they need
the program itself.

A union in an expression with no `^` is decided part by part. The expression is
brought to a union of intersections, with its complements at the literals, each
read over the inputs of the whole expression. The set is nonempty when one of
the intersections is, and empty when each of them is. So `(A ||| B) &&& C` is
decided as `A &&& C`, then `B &&& C`, each a game with no selector. When one of
them gives no verdict and none has a program, or the union has more than
`program-set-max-disjuncts` of them (64 by default), the whole compiled
specification decides. An uninterpreted constant has one value for the whole
set, which the system chooses: a value that gives the union a program gives one
of the intersections one. An expression none of whose operands reads an input,
with no two complements in one intersection, is then decided as the plain
combination of the specifications: there `-` is the negation and `|||` the
disjunction. The inputs a session declares and no operand reads change no
answer, and cost nothing.

An intersection, alone or one of those parts, whose operands fall into parts
that share no output stream is decided part by part: it is nonempty when each
part is. So `-(always o1[t] = 0) &&& -(always o2[t] = 0)` asks two small
questions. Operands that share an uninterpreted constant, or a stream read
before step 0, stay together: its one value is the same for all of them.

An intersection that stays together is decided per group of output streams when
its operands allow it: at most one is complemented, none reads an uninterpreted
constant, each is a conjunction of `always` statements with no temporal operator
in their bodies, and every stream of them is read at step `t` (no lookback, no
fixed step, no time constraint). Every statement then starts at step 0, and
`always (A && B)` is `always A && always B`. The conjuncts are grouped by the
output streams they share; an input joins no group, and the conjuncts that write
no output make one group. The set of an operand is the product of the sets of
its groups. Hence `X &&& -Y` is nonempty when, on one group, the statements of
`X` have a program outside those of `Y`, and on every other group the statements
of `X` have a program: about two decisions per group, each over the inputs of
the whole expression, and none on a group where the statements of `Y` are among
those of `X`. Two spellings of one value made of many independent parts are
compared so, with no decision over all their outputs at once. Over finite traces
the system ends the trace once for all the groups, and the intersection is
decided whole.

`sometimes χ` has one reading: the programs that reach `χ` whatever the
inputs do, which is `F χ` under the game. The programs with *some* input
sequence that reaches `χ` are `{ always !χ }:tau'`, written
`-(always !χ)` as a specification:
`realizable -(always ([t > 0] || i1[t]:sbf != 1))` is `T`.

Two negations are available, and they mean different things. `!` negates a
formula on each trace (`always !(o1[t] = 1)`, `{ !S }:tau`). `'` on a value of
type tau, and `-` before a specification, are the complement of a set of
programs. Every complement of a set over inputs adds one atom per input stream
to the formula `ltlsynt` decides, and a union adds one, so the game grows with
each of them: a union of eight complements of a copier already takes `ltlsynt`
more than a minute. Whether a value is `0` or `1` needs no such formula when no
two of its `{ }` constants share an output stream or an uninterpreted constant:
it then follows from the constants one by one, however many complements there
are. A verdict on an intersection with several complements, `X &&& -Y &&& -Z`,
needs no such game either: it is nonempty exactly when `X &&& -Y` and `X &&& -Z`
are, and each is asked alone. A value before step 0 and an uninterpreted
constant are chosen before any input is read, so an intersection that reads one
is decided whole, as is one whose program `explain` shows. No option changes the
meaning of the operations. The former option `ba-complement` is an unknown
option.

`realizable`, `unrealizable`, `ltl`, `unrealizable_core` and `explain`
accept a specification with semantic operators. So do `run`, a
specification file and `tau gen`, which play the compiled specification.
Through the C++ API, `api::program_set_realizable` says whether a term of
type tau is nonzero, and `api::program_set_compile` gives the compiled
specification and the names of its hidden streams.

The splitter compares specifications by trace implication. When every trace
of `S1` satisfies `S2`, every program that realizes `S1` realizes `S2`, so
`{ S1 }:tau <= { S2 }:tau`; the converse does not hold. The pointwise revision
asks this for the steps to come, after any steps before
([Pointwise revision details](#pointwise-revision-details)), and no game is
played at each update.
`{ always o1[t]:sbf = 1 }:tau <= { always ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf) }:tau`
is `T`. Without the constraint it is `F`: after a past with `o1[-1] = 0` the right
one asks `o1[0] = 0`.

### Atomlessness and split streams

Type tau is atomless: every nonzero value `x` has a value `y` with
`0 < y < x`. `normalize all y:tau (y = 0 || ex x:tau (x != 0 && x < y))`
is `T`.

The splitter builds such a `y` with as few new streams as it can: a
stream it tests becomes part of the value, prints with it and is read
wherever the value goes. Let `x` be `{ S }:tau`, not 0.

First it tries the output streams `x` already reads, in the order of their
names (at most 4 of them): for a stream `o` of type `T`, the candidates are
`x & { always o[t]:T = c }:tau` for `c` = 0, 1 and, when `T` is atomless
and not tau, `T`'s own split of 1 (for sbf, `x1`). The first candidate `y`
with `y != 0` and `x & y' != 0`, both decided by the algebra's own tests, is
the split. `{ always o1[t]:sbf != 0 }:tau` splits into its programs that
keep `o1` at 1: some programs of `x` do (so `y != 0`), and some write `x1`
there (so `y != x`).

When none of these candidates serves, a new stream does. A stream that `S`
fixes cannot split `x`: in `{ always o1[t]:sbf = 0 }:tau` or
`{ always o1[t]:bv[1] = i1[t]:bv[1] }:tau` a condition on `o1` gives `x`
back, or 0, and `1` reads no stream at all. Take the least `n` such that
no formula involved reads `o__split<n>`, the value and what it is compared
with, also inside the constants they hold. Then let `y` be
`{ S && always o__split<n>[t]:tau = 0 }:tau`: it is not 0, and it is below `x`
and not `x`. No value is an atom.

The stream has to be an output, because the program chooses its values. A
condition on a new input, such as `always i__split<n>[t] = 0`, holds of no
program, since the environment chooses inputs, and it would give 0.

An uninterpreted constant does not split. `<:c>` is one symbol of the
signature, the same in every constant, and its value belongs to the model,
not to the program. Once its value is fixed, a condition on `<:c>` holds of
every program or of none, so it gives `x` or 0 and never a part strictly
between them. `solve x:tau != 0 && x < { always o1[t]:sbf = <:c>:sbf }:tau`
splits with `o__split1`, and chooses `<:c>:sbf := { 0 }:sbf`.

Over infinite traces, the default, the guard is
`always o__split<n>[t]:tau = 0`, as above. Over finite traces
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

Temporal normalization of G specification reached fixpoint after 0 steps, yielding the result:
...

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

An uninterpreted constant `<:c>` inside a value of type tau, or in an
operand of a semantic operator, is a parameter of the expression. It is a
constant symbol of the signature, as it is anywhere else, and it is never
quantified, neither by the program nor by the environment. One name is one
constant in every value and operand of the expression. The decision reads
it as it reads the uninterpreted constants of any specification:
`{ always (i1[t]:sbf & <:c>:sbf = 0) }:tau != 0` normalizes to
`<:c>:sbf = 0`, the condition under which
`realizable always (i1[t]:sbf & <:c>:sbf = 0)` is `T`. Through the C++ API
the parameters can be given values: `api::program_set_realizable(term, values)`
substitutes them in every constant before deciding, with
`program_set_with_values`, and `program_set_compile` lists the parameters
(`parameters`, each with its name, its type and the constant to key the
value by). `ltl` names each parameter.

## **Satisfiability and execution**

### Satisfiability

The notion of satisfiability in the Tau language is non-standard and conceptually defined in such a way
that a satisfiable Tau specification can be executed indefinitely regardless of the
inputs given to the specification. In particular, a specification is unsatisfiable
if a particular sequence of inputs would result in a contradictory situation.

This notion of satisfiability is achieved by a certain quantification pattern of
streams, which we call *time-compatibility*. More precisely, all input streams are quantified
universally and all output streams are quantified existentially in such a way that
1. the ordering of
   quantifiers is increasing with respect to the time step to which the quantified variable refers and
2. the outputs always depend on the inputs in a given step.

More informally, we can think of the phrase that _for all input,
there exists output at each point in time such that the Tau specification
can be satisfied_ (in the standard sense).

The following example shows the explained quantification pattern for the body of the Tau specification `G(o1[t] = i1[t] && ( i1[t-2] = 1 -> o2[t-1] = 1 ))`:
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

This explanation of satisfiability neglects the fact that a contradiction can, in fact, occur only
after a specification is executed for a certain number of steps. The entire procedure is, hence, (much) more involved.
Further resources concerning the details can be found in the [theory section](#the-theory-behind-the-tau-language).

A specification without a temporal operator that reads `t` is refused as too
open; no implicit `always` is read into it. Write the `always` yourself, with a
guard for any read back: `sat always ([t > 0] -> o1[t]:bv[2] > o1[t-1]:bv[2])`
is unsatisfiable (an output that must grow forever within a finite range).

Some shortcuts come before the procedures below, and none changes an
answer. A formula without a temporal operator (so one that reads streams
only at fixed steps) over an algebra whose solver
decides a whole query (bitvectors) is first asked of that solver once, with
every stream position read as a value of its own; for `realizable` only
when the formula reads no input. An unsatisfiable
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

A fixed step far from step 0, such as `[t = 100001]` or `o2[100000]`, in an
`always` specification with no `sometimes` clause is decided quickly by `sat`,
`realizable` and `valid`: the steps are walked backward from the far step, and
a stretch between two fixed steps over which the state repeats is jumped by
its period, so its length and parity are kept exactly. Where that is not exact
(a state that keeps a quantifier, too many fixed steps, a fixed step that
reads outside one lookback window, a read of a later fixed step) the check
walks every step as before, which is slow but gives the same answer; only the
time and memory limits stop it. Under such a limit the outcome can differ from
the step-by-step check alone: the walk may answer where that check would reach
the limit, and a walk given back adds its own time to the check's. `run`, and
the self-check of a T (`ltl-self-check-steps`), still build the program step
by step, so for a far spec a T of `sat` is fast while the self-check is off (the default). With `sat`, the line
that reports the fixpoint of such a spec prints the condition on its first
steps that the walk found, not a program.

`run` builds such a part quickly too when the part is an `always` body with no
stream of type `tau` (not even `this`), no uninterpreted constant, no
arithmetic, cast or quantifier, and no fixed position read by its relation
(`o1[t] = o1[0]`), and the specification has a stream of a finite type, such as a
bitvector: one over `sbf` alone is built step by step.
Each step of the run then solves a formula of the size of the part's window
with the same solutions as the step-by-step program under the values played,
so memory, the steps the run pauses at and the inputs it reads are the same;
which value a free output takes may differ. Where that formula gives up, the
part takes the step-by-step program back and the step is solved again.

An `always` body that reads its own step alone, such as
`G([t > 100000] -> o1[t] = i1[t])`, starts quickly whatever else it holds,
inputs, arithmetic and uninterpreted constants included, also beside fixed
positions (`o1[0] = 0`). No step bears on another there, so the fixed positions
and one step of each stretch between the numerals of the time constraints tell
whether it can be kept.

A guard costs nothing where every step has a solution whatever was played before
it and whatever its inputs are, as in a specification or an update that defines its
outputs one by one: `[t > 19] -> o3[t] = o9[t-20]` beside `o9[t] = i2[t]`, over any type
but `tau`, with any look back and any numeral. Each step is then asked by itself, with
the guard read off the clock. Where a choice can leave a later step without a
solution, as in `o1[t] = o1[t-1] && ([t > 50] -> o1[t] = 1)`, the program has to look
ahead, and `run` builds it as said above.

A decision answers T or F, or an error that names why it gives no verdict: a
refusal with its reason, the user's error, an internal error (an `ltlsynt`
that gives no verdict, say; see [Realizability
algorithm](#realizability-algorithm)), or the `time-limit` or `memory-limit`
of the command (see [Time and memory limits](#time-and-memory-limits)). A
verdict that cannot be decided is reported as UNKNOWN (an error, never a T
or F answer) only in the cases this README names as not decided: a data quantifier around a
temporal operator that no rule decides (see [Known LTL
limitations](#known-ltl-limitations)); and a `{ }` constant whose condition
on an uninterpreted constant is not computed (see [Uninterpreted
constants](#uninterpreted-constants)). With `normalize-timeout` set, a command that needs
an elimination stopped by it answers UNKNOWN too, naming that limit. A call of a function or predicate
that no definition applies to is not undecided but the user's error, which
every decision gives before it decides anything (see [Functions and
predicates](#functions-and-predicates)).
A formula with a part that is not decided may get no verdict even where
another disjunct of it is satisfiable. Then ask for the disjuncts one by one. If
one of them is `T`, so is the formula. If all are `F`, the formula can still be
`T`: `sat i1[0] = 0` and `sat i1[0] != 0` are `F`, and their disjunction is `T`.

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

Note that before a Tau specification is executed, it is checked for satisfiability in the sense
that it can be executed indefinitely as described above. During this process the specification
is also converted to what we call _unbounded continuation_ which essentially adds all implicit
assumptions from a specification ensuring that the solutions for output stream values
do not make the execution contradictory in a future step.

It is not always the case that the values which can be assigned to outputs are unique.
For this reason, a single specification can give rise to a multitude of different programs
differing in the choices made for assignments. As a result, during execution only
one of possibly many programs is executed. The execution process in Tau, however,
is fully deterministic, so that the same program is always chosen for the same specification.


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
no definition, `fex x h(x)` is `h(0) | h(1)`, where the call is read by the values of
the function (see [Functions and predicates](#functions-and-predicates)). A body with
arithmetic, a cast, `min`/`max`, a call that holds `x` over a type with arithmetic or a
quantifier that remains keeps the functional quantifier as an atomic term, and the
commands `dnf`, `cnf` and `mnf` keep it over every call that holds `x`. Over
bitvectors the solver decides such a term bit
by bit: bit `i` of `fex x f` is 1 when some value of `x` makes bit `i` of `f` 1,
and bit `i` of `fall x f` is 1 when every value does. So `(fex x (x + y:bv[4])) = 0`
is unsatisfiable, since `x + y` takes every value as `x` does. A decision
applies the definitions first, so a function reference still in the body
calls a function that no definition applies to, and the decision refuses it
(see [Functions and predicates](#functions-and-predicates)),
* the conjunction operator `&` may be omitted between two operands, so `x y`,
and with `charvar` on (the default) `xy`, is the same as `x & y`,
* `function` is the non-terminal symbol used to incorporate function definitions (see the subsection
[Functions and Predicates](#functions-and-predicates)),
* `constant` stands for an element from an available Boolean algebra. The type of the constant
determines the type of the Boolean function (see subsection [Constants](#constants) for details).
* `uninterpreted_constant` stands for an uninterpreted constant from the fixed Boolean
algebra: a symbol for one element, the same wherever its name stands, which nothing
quantifies (see [Uninterpreted constants](#uninterpreted-constants)). Its syntax is as follows:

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

So it is not a table that gives every argument a value of its own. Over `bv[8]`,
`f(0) = 0` leaves `f(x) = f(1) & x`, and the value at `{5}` has no bit that 5
does not have:

| Command | Answer |
|---|---|
| `sat ex f:bf[1]<bv[8]> (f(0) = 0 && f({5}:bv[8]) = {4}:bv[8])` | `T` |
| `sat ex f:bf[1]<bv[8]> (f(0) = 0 && f({5}:bv[8]) = {7}:bv[8])` | `F` |

### Types

The number of arguments and the algebra are read from the formula: from the
applications of the function and from what it is compared with. Both can be
written:

| Type | Functions |
|---|---|
| `bf` | Boolean functions, the number of arguments and the algebra read from the formula |
| `bf[2]` | of two arguments |
| `bf<sbf>`, `bf[2]<bv[8]>` | with arguments and values in the algebra named |
| `bf[1]<bf[1]<sbf>>` | whose arguments and values are functions themselves |
| `sbf[2]` | of two arguments in `sbf`, with the values 0 and 1 at the arguments 0 and 1 |
| `bf[1]<sbf[1]>` | over the finite algebra `sbf[1]`, whose four elements are 0, 1, `{x1}:sbf` and `{x1'}:sbf` |
| `sbf` | an element of `sbf` with any letters, see below |

`bf` and `sbf` differ in the values at 0 and 1: `f(0)` is any element for
`f:bf[1]<sbf>`, and 0 or 1 for `f:sbf[1]`. What cannot be read from the formula has
to be written, as in `ex f:bf[2]<sbf>` or after an application, as in
`f(x, y):sbf`: a command is refused when nothing gives the
number of arguments of a function or its algebra. A function has no default
algebra, unlike an element, which is of type `tau` when nothing types it. Refused
as well is a function that is applied to different numbers of arguments, compared
with an element, or written with a type other than the one it is bound with. A
declared type stands for its definition here as well: with `type A = sbf`,
`ex f:bf[1]<A>` is `ex f:bf[1]<sbf>`. A function takes elements of one algebra, no
tuples: a tuple as an argument counts as its members.

Within the scope of a quantifier a name is what the quantifier binds. `f(0)` below
`ex f` applies this f, also when there is a definition of the same name, and is
refused where f is an element, as below `ex f:bv[2]`. A function that nothing binds is
one of the unknowns in `solve`. The commands that answer `T` or `F` refuse it, as they
refuse a free variable.

### Applying a function

The arguments go by their place. An argument is any term of the algebra, also one
with functions in it, as in `f(f(x))`. In a constant of type `sbf` the letters
`x1`, `x2`, ... are the first, second, ... argument:

```
valid all f:sbf[2] (f = {x1 x2'}:sbf -> (all x, y f(x,y) = x & y'))
```

A definition that gives a constant stands for this constant: with
`h() := {x1}:sbf`, the formula `f = h()` says the same as `f = {x1}:sbf`.

The parenthesis follows without a space. A term that is a function can be applied
to one argument in the same way: `(f | g)(x)` is `f(x) | g(x)`, `f'(x)` and `(f)(x)'`
are `(f(x))'`, and `f(g)(0)` is the value of the function `f(g)` at 0. The argument
has the type it has without the parentheses, and a name in it is the one that is
bound outside: `(fex x f)(x)` is `f(x)`. For elements
this is the product, as everywhere in Tau: `(x)(y)` is `x & y`. With a space, as in
`f (0)`, a function in front is refused.

A variable of type `sbf` without a number can be applied as well. It is an element
of `sbf`, which may have any letters. Applied to k arguments, its letters `x1`,
..., `xk` are replaced by the arguments and the others stay in the value. So
`f(0)` never has the letter `x1`:

| Command | Answer |
|---|---|
| `sat ex f:sbf (f(0) \| f(1)) = {x2}:sbf` | `T` |
| `sat ex f:sbf f(0) = {x1}:sbf` | `F` |
| `sat ex f:bf[1]<sbf> f(0) = {x1}:sbf` | `T` |

This needs a formula without free variables; beside them it is not decided yet.
`ex f:sbf f(0) = a` says of `a` that it does not have the letter `x1`, which is
`a(0) = a(1)`: `sat all a:sbf ((ex f:sbf f(0) = a) <-> a(0) = a(1))` is `T`, but Tau
does not give that formula itself. `solve` gives values and no formula, so there free
variables are allowed. With streams, `sat` answers when the formula reads output
streams only, all at the current step: `sat always ex f:sbf f(0) = o1[t]` is `T`.
Most other formulas with streams are refused, such as those that read `o1[t-1]`.
`sbf[n]` and `bf[n]<sbf>` have no such restrictions.

### `ex` and `all` beside `fex` and `fall`

`ex f` and `all f` are quantifiers of formulas: they range over functions, and
what they give is true or false. `fex x` and `fall x` are quantifiers of terms:
they range over the elements `x` and give an element, the join or the meet of the
values. They can be used together:

```
valid all f:bf[1]<sbf> (f(0) & f(1) = fall x f(x))
valid all f:bf[1]<sbf> ((all x f(x) = 0) <-> (fex x f(x)) = 0)
```

### Comparing functions

A comparison of functions holds when it holds at all arguments: `f <= g` is
`all x f(x) <= g(x)`, and likewise `f = g` and `f < g`. So `f < g` says more than
`f <= g && f != g`, which allows equal values at some arguments: for `f(x) = 0`
and `g(x) = x`, `f <= g` holds and `f < g` does not, since `x` can be 0. A
constant of the algebra stands for a constant function.

The values are compared as elsewhere, so functions with bitvector values are
compared as unsigned numbers at every argument. The order of the Boolean algebra
is another one, written `f & g' = 0`. It is the stronger one: the number 1 is
less than 2, but `{1}:bv[2] & {2}:bv[2]'` is not 0.

| Command | Answer |
|---|---|
| `valid all f:bf[1]<bv[2]> all g:bf[1]<bv[2]> (f & g' = 0 -> f <= g)` | `T` |
| `valid all f:bf[1]<bv[2]> all g:bf[1]<bv[2]> (f <= g -> f & g' = 0)` | `F` |

### Examples

| Command | Answer | Why |
|---|---|---|
| `valid all f:bf[2]<sbf> ex g f <= g` | `T` | `g = 1` is above every `f` |
| `valid all f:bf[1]<sbf> ex g f < g` | `F` | nothing is above `f = 1` |
| `sat ex f:bf[1]<sbf> all x f(x) != x` | `T` | `f(x) = x'` |
| `valid all f:bf[1]<sbf> ex x f(x) = x` | `F` | the same function has no fixed point |
| `sat ex f:bf[1]<sbf> (f(0) = f(1) && (all x, y (f(x) = f(y) -> x = y)))` | `F` | equal values at 0 and 1 make a constant |

A formula with free variables gives the condition on them. `n` prints it without
the function:

| Command | Result |
|---|---|
| `n ex f:bf[1]<sbf> (f(a) = 0 && f(b) = 1)` | `a:sbf^b' = 0`, that is `b = a'` |
| `n all f:bf[1]<sbf> (f(a) = 0 -> f(b) = 0)` | `a:sbf^b = 0`, that is `a = b` |

### `solve`

`solve` gives values to what is free in its argument, to the variables and to the
functions. A name that is applied, that no quantifier binds and that has no
definition is a free function. Its value is printed like a definition, with the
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
| `solve f:bf[1]<sbf>(0) = 1 && (all x f(x) = 0)` | no solution |
| `solve f:sbf = f && f(0) = {p}:sbf && f(1) = 0` | `f := { p x1' }:sbf` |

The number of arguments and the algebra are read from the formula, or written, as
under a quantifier: at an application, `f(0):sbf`, or on the function itself,
`f:bf[1]<sbf>(0)`. A function of more arguments has its type at an application,
`f(x, y):sbf`, or where it stands alone, as in `f:bf[2]<sbf> = g`. When nothing
says the algebra, as in `solve f(0) = 1`, the command is refused and says what to
write.

What `ex` or `all` binds is not solved for, a function as little as an element:

| Command | Value |
|---|---|
| `solve (all x:sbf f(x) = x') && y = f(0)` | `y := { 1 }:sbf` and `f(x1) := x1'` |
| `solve ex f:bf[1]<sbf> all x:sbf (f(x) = x' && y = f(0))` | `y := { 1 }:sbf` alone |
| `solve ex f:bf[1]<sbf> f(0) = 1` | nothing to solve for: `solution: { }` |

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

### What is not supported

These are refused with a message:

* one function for all steps, as in `ex f always ...`. A function can be chosen
at each step, as in `always ex f:bf[1]<sbf> f(o1[t]) = 1`,
* streams whose values are functions, and functions passed to definitions,
* more than 16 arguments, those of the values included when these are functions: a
function is given by its values at the 2^n tuples of 0 and 1,
* functions over a type that is no Boolean algebra, such as `qlt`,
* an applied variable of type `sbf` without a number in a formula with free
variables outside of `solve`, or with streams, except in `sat` when only output
streams are read, all at the current step.

What is refused depends on these features alone. When formulas are accepted, so
are their negation, conjunction and disjunction. A hard formula is not refused,
but it can take long.

### How it is decided

A quantifier over functions is always replaced by a condition on elements, so
nothing is approximated. In the worst case the condition ranges over the 2^k
values at 0 and 1. Tau first looks for shorter ways:

* functions that occur in one equation or under one block of quantifiers are
removed by naming their values, without writing out all 2^k of them,
* variables that meet at most one inequation are removed by Boole's expansion,
which is exact in every Boolean algebra in that case,
* over finite algebras, a closed formula that is left is decided by a SAT solver,
which tries functions and learns from each counterexample (in builds for Linux
with bitvectors; other builds use the 2^k values).

What takes time is mostly the number of arguments and the number of alternations
between `ex` and `all`.

## **Operators between Boolean algebras**

A function of the last section works on each point of the algebra alone. An operator
does not: it is a map from one Boolean algebra to another one, or to itself, that
keeps some of the operations. "Everybody who has a report in `x`" is one: who has a
report in `x` or in `y` has one in `x` or has one in `y`, and nobody has one in the
empty set. `ex` and `all` range over operators, and a constant can be one:

```
sat ex r:hemi<sbf,sbf> (r({p}:sbf) = {q}:sbf && r({p'}:sbf) = {s}:sbf && r(1) = 1)
sat <:boss>:hemi<sbf,sbf>(<:sales> | <:support>) != <:boss>(<:sales>) | <:boss>(<:support>)
```

Both answer `F`. In the first, `r(1)` has to be `r({p}) | r({p'})`, which is
`{q | s}`. The second asks for a relation of which nothing is known but that it is
one.

### The kinds

An operator `h` from A to C is a map from the elements of A to those of C with the
properties of its kind:

| Type | What `h` keeps | Example |
|---|---|---|
| `hemi<A,C>` | `h(0) = 0`, `h(x \| y) = h(x) \| h(y)` | who has a report in `x`; over `bv[8]`, `x << 1` |
| `hom<A,C>` | all operations: `h(1) = 1` and `h(x') = h(x)'` as well | a renaming; over `bv[8]`, a rotation |
| `xhemi<A,C>` | `h(0) = 0`, `h(x ^ y) = h(x) ^ h(y)` | over `bv[8]`, a parity or a CRC |
| `gh<A,C>` | on functions: all operations and the constants | putting functions in the place of the arguments |
| `lh<A,C>` | on functions: `h(0) = 0`, `\|`, and a constant factor, `h(c & f) = c & h(f)` | the values reached along a relation of arguments |

`ex h:hemi<A,C>` means some map of this kind, any one, and `all h:hemi<A,C>` all of
them. A hemimorphism, the first kind, need not keep `&` or `'`; what follows from
the two equations alone is that a larger argument has a larger value.

A and C can be `sbf`, `tau`, `bv[n]`, `qint` and the function types `bf[k]<..>` and
`sbf[k]`. They can differ, as in `hemi<bv[4],sbf>`. They may be left out where the
formula tells them, as in `ex h:hemi h(x:sbf) = y:bv[4]`; an operator whose algebras
nothing tells is refused, and after `overflow off` they have to be written. The values
of `int[n]` and `float[e,p]` are numbers: take `bv[n]` for their bits. A declared type
stands for its definition here as well: with `type A = sbf`, `ex h:hemi<A,bv[4]>` is
`ex h:hemi<sbf,bv[4]>`. The only thing one does with an operator is to apply it to
one argument, and `h(g(x))` is what two do one after the other. The parenthesis follows
without a space.

Over `bv[n]` the union is the bitwise "or", and `<=` is the order of numbers. That
`a` is a part of `b` is written `a & b' = 0` there. On the other algebras `a <= b`
says the same.

### An operator that is a constant

`<:r>` is one operator for the whole command, chosen before the first step like any
constant `<:c>`: `sat` asks for some operator, `valid` for all. Its type is written
at least once in the command:

| Command | Answer |
|---|---|
| `sat <:a>:sbf <= <:r>:hemi<sbf,sbf>(<:b>:sbf) && <:a> & <:b> = 0 && <:a> != 0` | `T` |
| `sat <:a>:sbf <= <:r>:hemi<sbf,sbf>(<:b>:sbf) && <:a> & <:r>(<:b>) = 0 && <:a> != 0` | `F` |
| `valid <:r>:hom<sbf,sbf>(<:a>:sbf & <:b>:sbf) = <:r>(<:a>) & <:r>(<:b>)` | `T` |

This is how a description logic is written: a class is an element, a role a constant
of type `hemi`, "has some `r` in `x`" is `<:r>(x)`, "has all its `r` in `x`" is
`<:r>(x')'`, and "every `a` is a `b`" is `a <= b`.

Two statements can share such a constant though neither says what it is, also under
temporal operators. Each of these two is realizable, their conjunction is not:

```
always o1[t]:sbf <= <:boss>:hemi<sbf,sbf>(<:sales>:sbf | <:support>:sbf)
(always (o1[t]:sbf & <:boss>:hemi<sbf,sbf>(<:sales>:sbf) = 0 && o1[t] & <:boss>(<:support>:sbf) = 0)) && (sometimes o1[t] != 0)
```

A constant that is followed by a parenthesis is applied only if it has the type of an
operator in the command. `<:c>(x)` with an element `<:c>` is the product `<:c> & x`.

### Operators that are written

An operator can be given by what it does to blocks. The value of
`hemi(p -> a, q -> b)` at `x` is the union of the `a` and `b` whose block, `p` or `q`,
meets `x`:

| Command | Answer |
|---|---|
| `valid hemi({p}:sbf -> {a}:sbf, {q}:sbf -> {b}:sbf)({p & q'}:sbf) = {a}:sbf` | `T` |
| `valid all x:bv[2] hemi({#b01}:bv[2] -> {#b10}:bv[2])(x) = (x << {1}:bv[2])` | `T` |

A definition gives it a name. This one rounds up to the classes `{p}` and `{p'}`:

```
J(x) := hemi({p}:sbf -> {p}:sbf, {p'}:sbf -> {p'}:sbf)(x)
valid all x:sbf (x <= J(x) && J(J(x)) = J(x))
```

It answers `T`. A `gh` is written as the functions it puts in the place of the
arguments `x1`, `x2`, .... An `lh` is written as a relation, a function of the
argument and then of the result. In a constant only the letters of the arguments
are replaced, and the others stay: every `s:gh<bf[1]<sbf>,bf[1]<sbf>>` gives
`{x3}` at `{x3}`. An `lh` between `sbf[k]` and `sbf[m]` relates their points, so it
is written in the letters `x1` to `x(k+m)` alone:

| Command | Answer | Why |
|---|---|---|
| `valid ({x2}:sbf, {x1}:sbf):gh({x1 & x2'}:sbf) = {x2 & x1'}:sbf` | `T` | it exchanges the arguments |
| `valid {x1' & x2}:lh<sbf[1],sbf[1]>({x1'}:sbf) = {x1}:sbf` | `T` | it leads from 0 to 1 |

### Examples

| Command | Answer | Why |
|---|---|---|
| `sat ex h:hemi<bv[4],bv[4]> (h({#b0011}:bv[4]) = {#b0110}:bv[4] && h({#b0101}:bv[4]) = {#b1100}:bv[4])` | `T` | a wiring with these two values |
| `sat ex h:hemi<bv[4],sbf> h({#b0001}:bv[4]) & h({#b0010}:bv[4]) != 0` | `T` | disjoint arguments may have a value in common |
| `sat ex h:hom<bv[4],sbf> h({#b0001}:bv[4]) & h({#b0010}:bv[4]) != 0` | `F` | not for a hom |
| `sat ex h:hom<bv[1],bv[1]> ex x h(x) = x'` | `F` | the only hom keeps both elements |
| `sat ex h:hom<sbf,sbf> ex x h(x) = x'` | `T` | one may exchange `{p}` and `{p'}` |
| `valid all h:hemi<sbf,sbf> all x all y (x <= y -> h(x) <= h(y))` | `T` | |
| `sat always (ex h:hemi<sbf,sbf> (h(i1[t]:sbf) = o1[t]:sbf && o1[t] != i1[t]))` | `F` | the input 0 has the value 0 |
| `sat ex r:hemi<sbf,sbf> ((all x:sbf x <= r(x)) && r({p}:sbf) = {q}:sbf)` | `F` | `{p}` is no part of `{q}` |

The operator of the seventh line is chosen anew at each step.

### What is not supported

These are refused with a message:

* an operator from an infinite algebra (`sbf`, `tau`, `qint`, functions over them)
with a condition on all arguments, as in `ex h:hemi<sbf,sbf> all x h(h(x)) = x'`: a
variable in its argument is bound by `all` within the scope of `ex h`, or by `ex`
within that of `all h`. Such formulas are undecidable in general. Accepted are those
where some operators only have to be small, or only to be large, as in
`all x h(x) <= a`, and two
conditions on the hemimorphisms of a quantifier: `all x x <= r(x)` and
`all x g(x) <= h(x)`,
* a constant `<:r>` from an infinite algebra that is applied to a bound variable or to
a stream value. Its arguments are made of constants, without a division, a remainder or
a cast. Operators from `bv[n]`, and those that are written, can be applied to anything,
* one operator for all steps that is bound, as in `ex h always ...`; use a constant, or
choose the operator at each step. The same holds for `ex h p(h(o1[t]))` when the
definition of `p` has a temporal operator, since a call stands for its definition,
* constants of type `gh` and `lh`, and constants from or to functions,
* a `gh` or an `lh` to functions over another algebra, as in
`gh<bf[1]<sbf>,sbf[1]>`: both keep the elements that the functions are over, and
`{p}` is none of `sbf[1]`,
* an operator of another kind between functions with more than 16 arguments together,
except a `hom` from `sbf[k]` to `sbf[m]`,
* streams of operators, operators passed to definitions, and operators in definitions
of recurrences,
* an operator applied to a variable of `fall` or `fex`, as in `fex x h(x)`,
* an operator in a term that stands alone, as in `n hemi({p}:sbf -> {q}:sbf)({a}:sbf)`:
ask a formula, as in `solve hemi({p}:sbf -> {q}:sbf)({a}:sbf) = x`,
* an operator from one algebra to another in the definition of a term, which has one
type. Write it where it is applied, or define a formula:
`J(x:bv[2], y:sbf) := (y = hemi({#b01}:bv[2] -> {a}:sbf)(x))`. Nor can one stand in an
argument of a predicate whose definition has a temporal operator.

What is refused depends on these features alone. When formulas are accepted, so are
their negation, conjunction and disjunction.

`solve` gives values for elements and functions, not for operators.

### How it is decided

An operator is always replaced by a condition on elements, so nothing is
approximated:

* an operator from `bv[n]` is given by its n values at the elements with one bit,
* otherwise the values at the arguments that occur are named, and one condition says
that some operator has these values: what is true of the arguments in the operations
that the kind keeps is true of the values. For a `hemi` and the arguments `a`, `b` with
the values `u`, `v`: `a = 0 -> u = 0`, `b = 0 -> v = 0`, `a <= b -> u <= v`,
`b <= a -> v <= u`,
* a closed formula over infinite algebras is decided without writing this condition
out, by the sets of points that a model can have,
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
      | ("neg" _ "(" _ term _ ")") | ("abs" _ "(" _ term _ ")")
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
| `neg(x)`          | the opposite, `0 - x`; `-x` will replace it            |
| `abs(x)`          | the magnitude of a signed value, of type `int[n]` only |
| `(int[n])`        | cast of a term to a signed integer of width `n`        |

### Quantifiers over bitvectors

A quantified bitvector variable is eliminated symbolically, at any width,
when the conditions on it do not compete for its bits. In

```
qelim ex x:bv[32] ((x & c) = 0 && (x & a) != 0 && (x & b) != 0).
%1: a:bv[32] c' != 0 && b:bv[32] c' != 0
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

(`-` binds looser than `|`, so `a|b-{ 1 }` is `(a|b) - { 1 }`.) This works for
up to three inequations that compete for a variable. With more of them, or when the quantifier stands inside
another one that stays, the quantifier may stay in the printed formula, and
`qelim` then warns that it does. `n` and the commands that decide a formula do
not write such subtractions.

### `0` and `1` in bitvectors

As in every Boolean algebra, `0` and `1` denote the bottom and the top
element. For `bv[n]` the bottom is the all-zeros vector and the top is the
**all-ones** vector `2^n - 1`, so `1:bv[8]` is `255`. The number one is a
constant, `{1}:bv[8]`. This holds wherever a bare `1` stands in a formula,
as written and as printed:

| written                    | meaning for `bv[8]`                                   |
|----------------------------|-------------------------------------------------------|
| `1:bv[8]`, `x + 1`         | `255`; `x + 255`, i.e. `x - 1` modulo 256             |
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

An input takes every form a formula takes, `{ 300 }`, `{ #x12c }`, each with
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

Every other number needs no braces: `x + 5`, `255:bv[8]` and `10` are
`x + {5}`, `{255}:bv[8]` and `{10}`. **Only the number one does**: `x + 2` adds two and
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
negative number -56 in `int[8]`. Being self-delimiting they take no part in
operator precedence, and the names `min` and `max` are reserved: a user
function of that name cannot be called with exactly two arguments.

The `(bv[n])` entry is a cast. It converts its operand to the bitvector type
of the given width, for example:

```
(bv[8]) x:bv[4] = { #x0f } : bv[8]
```

Written without a width, the cast takes the width of the other side of its
atom, else the width of its operand: `(bv) x:bv[4] = y:bv[8]` is
`(bv[8]) x:bv[4] = y`, and `(bv) x:bv[4] = 0` is `x = 0`.

The cast operand must be a parenthesized term, a constant, a variable, a
function call, a `min` or `max` call, `0`, `1`, a negation, a functional
quantifier or another cast; wrap anything else in parentheses. An operand is
typed on its own, and each variable in it needs its type written,
`(bv[8]) (x:bv[4] & z:bv[4])`: a bare `0` with nothing else to type it takes the width of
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
and must be in the range of the type: `{-8}:int[4]` to `{7}:int[4]`. From 2 on it
needs no braces, `x:int[4] < 7`; a negative one does, as a term has no sign. Binary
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
| `neg(x)`, `abs(x)`                      | the opposite and the magnitude; `abs` is refused on `bv[n]` |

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
that a run must choose takes the least number from 0 up that its condition
allows, and only when there is none the least negative one.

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
| `neg(x)`, `abs(x)`, `copysign(x, y)`             | the sign bit flipped, cleared, taken from `y`      |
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
stands on a line, before the statements of a specification or first in the braces of a
constant, and `reset` restores the default. An operation keeps the rounding it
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

Under `overflow off` a zero divisor gives no value, and the atom that holds
it is false (see [Typed widths: `overflow off`](#typed-widths-overflow-off)).

### Overflow warnings

A value without an exact meaning is never an error, but a specification
that relies on one is flagged. After `realizable` or `unrealizable` in the
REPL, and after the string `realizable` and `unrealizable` of the C++ API,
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
no warning. A subtraction of two constants, a shift by a constant amount, and
a division or remainder by a nonzero constant are never cases. The same
operation written twice in one atom is warned once.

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
it. Each operation costs a
satisfiability question, and one that a run reaches also a `solve` for the
example and, after a realizable verdict, a realizability question. A
question that passes `bv-solve-timeout`, or that fails, leaves the verdict as
it is; its warning says that it was not decided and what stopped it, the
limit by name or the error of the question:

```
overflow: the divisor is 0, where the quotient is the maximum of its type, and whether a run of the specification reaches it could not be decided: bitvector time limit reached (bv-solve-timeout, 1 s) (value=...)
```

At most 8
operations of a specification are checked; past them a warning says how many
were not (`overflow: 3 further operations were not checked (at most 8
are)`). `set overflow-warnings off` (`--overflow-warnings false`) turns the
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
* in a tau constant, it is the first part inside the braces:
  `{ overflow off. all x:bv[8] ((bv[9]) x <= x + x) }:tau`. A constant
  without one is read in the mode where the constant stands.

A formula, a definition or a constant is typed once, when it is read. The
result carries its widths and no mode, so a definition made under
`overflow off` keeps its exact arithmetic when it is called under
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
| `a + b`                                 | `max(W(a), W(b)) + 1`; `W(a)` when `W(b)` is 0 (`a + 0`) |
| `a * b`                                 | `W(a) + W(b)`                                           |
| `a << k`, `k` a written constant        | `W(a) + k`                                              |
| `a >> k`, `k` a written constant        | `W(a)`                                                  |
| `a / b`                                 | `W(a)`                                                  |
| `a % b`                                 | `W(b)`                                                  |
| `min(a, b)`, `max(a, b)`                | `max(W(a), W(b))`                                       |
| `a'`, `a & b`, `a \| b`, `a ^ b`, `!&`, `!\|`, `!^` | the operands' width, which must be one         |
| `(bv[n]) a`                             | `n`: narrowing drops the high bits, widening zero-extends |
| `(bv) a`                                | `W(a)`, also beside a side of another width: `(bv) y:bv[8] = x:bv[4]` is refused (write the width, `(bv[4]) y:bv[8] = x:bv[4]`; under `overflow on` it narrows `y` to 4 bits) |
| `fall x t`, `fex x t`                   | `W(t)`, which must be the width of `x`                  |
| a call `f(a1, ...)`                     | the type of `f`, which each argument must have          |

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
| `a - b`, both `bv` or both `int`        | `int[max(W(a), W(b)) + 1]`                              |
| `a + b`, `a * b`, both `int`            | an `int` of the width in the table above                |
| `neg(a)`; `abs(a)`, `a` an `int`        | `int[W(a) + 1]`                                         |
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

A function is a Boolean function: one type for its result and all its
parameters, as under `overflow on`, and a type written on the head,
`f(x):bv[8] := x'`, types the parameters too. Under `overflow off` a
function cannot do arithmetic, a present limitation: a definition whose
head or body holds `+`, `-`, `*`, `/`, `%`, `<<` or `>>` is refused (Boolean
operators, complement, casts, `min` and `max` are fine). Write a predicate,
which is a formula and may do arithmetic, `p(a:bv[8], r:bv[16]) := a * a =
r`, or write the expression in place. A function defined under `overflow
on` keeps its arithmetic when called under `overflow off`.

These are type errors, each with what to write instead:

* a comparison or an interval whose sides differ in width:

  ```
  overflow off. sat x:bv[8] + y:bv[8] = z:bv[8]

  the sides of `x:bv[8]+y:bv[8] = z:bv[8]` have widths 9 and 8.
    Write `(bv[8]) (x:bv[8]+y:bv[8]) = z:bv[8]` to compare modulo 2^8, or `x:bv[8]+y:bv[8] = (bv[9]) z:bv[8]` to compare exactly.
  ```

* a Boolean operator over different widths, a call argument whose type is
  not its parameter's;
* a term whose width nothing determines: `x:bv[8] + {3}`, `0 + 0`,
  `(0 !& 0) * x` (a complement of `0` is all ones of a width nobody gave);
* a comparison of an `int` with a `bv`, as of a difference with an unsigned
  value: `x:bv[8] - y:bv[8] = z:bv[8]` has the types `int[9]` and `bv[8]`;
  write `(bv[8]) (x - y) = z` to compare modulo `2^8`, or `x - y = (int[9]) z` to
  compare the numbers;
* a shift, `<<` or `>>`, by anything but one written number: `x << {2}` is
  fine, `x << y`, `x << f(y)` and `x << ({1} + {1})` are refused, also
  under a cast. Under `overflow on` a shift by a variable stays as it was;
* a width over the widest bitvector type, `bv[65535]`.

**Division and remainder by zero.** `x / 0` and `x % 0` have no value.
Under `overflow off` an atom that holds a division or a remainder is true
only where every divisor in it is not zero: `y:bv[8] = 0 && x:bv[8] / y = 0`
is unsatisfiable, and `y:bv[8] = 0 && !(x:bv[8] / y = 0)` is satisfiable.
The same holds for an argument of a predicate, for an operator between Boolean
algebras (its blocks, the values it gives them and its argument), and inside the
body of a predicate, whose atoms are typed as any other. A term on its own (`n 0 /
x:bv[2]`) that divides by 0, or by a term that holds a variable or a call
and so can be 0, is an error: it has no formula to be false in. Write it
inside a formula. Under `overflow on` the machine results stay.

`fex x t` and `fall x t` are the join and the meet of `t` over all values of
`x`, so they have a value where `t` has one at every value of `x`.
`(fex x:bv[2] ({3}:bv[2] / x)) = {3}:bv[2]` is false, as there is no quotient for
`x = 0`; with the divisor `x | {1}:bv[2]`, which is never 0, it is true. The same
holds for a cast from a floating-point type, which has no value where the
number does not fit (see [Floating point](#floating-point)):
`(fex x:bv[2] (bv[2]) (f16) x) = {3}:bv[2]` is true, as each of the four numbers
comes back.

**History.** An entry keeps the meaning it had where it was typed. An
entry typed under `overflow off` (or made from such an entry, or from a
command that holds a directive) is used as its typed tree in both modes:
every operator in it is already computed at a width where it cannot wrap.
An entry whose `+ - * / % << >>` were typed under `overflow on` can wrap:
under `overflow off` it is refused, as a whole command argument (`sat %1`)
and inside a formula (`sat (%1) && ...`), with a message that says to use
it under `overflow on` or to write the formula again. `min` and `max` mean
the same in both modes. An answer given under `overflow off` about a
definition made under `overflow on` is usable where its operators mean the
same in both: an unsigned sum or product, which prints under a cast to its
width, as in `(bv[4]) (x+y)`, or an unsigned shift. With a `/` or `%`, or a
signed `+ - * <<`, from that definition it is refused as well.

**A line of several commands.** Its commands run one by one, as under
"Basic REPL commands": each is typed in the mode and the state the
commands before it left, after an `overflow on|off` or a `reset` among
them as after any other command. A command refused when it is typed or
run, or one that names a history entry that does not exist, does not stop
the commands after it, unless `--error-quits` is set. A line that does not
parse runs none of its commands.

### Exact (widened) arithmetic mode

Everything above is *modular*: intermediate results wrap silently at the
operands' declared width, so a computation that must not overflow has to be
reasoned about with the guard patterns above, or, for addition and
subtraction only, with the `min`/`max` idiom that closes this section. Tau
also offers an opt-in **exact (widened) arithmetic mode** that instead
computes each atomic formula's arithmetic exactly, as over the naturals, at
whatever width is needed to avoid any overflow, and truncates only once, at
the point where a result is actually stored. Under this mode the
checked-multiplication gap admitted just above disappears: `min(i1*i2, K)`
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
  sets the default 65535 again) — like `bv-case-split`, a BA-declared option with no
  dedicated `api<node>` setter of its own.

**Semantics.** For every bitvector atomic formula (an equality, a
comparison, an interval), the mode computes, bottom-up, the minimum width
`W` at which none of the atom's arithmetic can overflow:

| Node                                     | Needed width                                               |
|------------------------------------------|------------------------------------------------------------|
| variable, io_var, constant               | the atom's own declared or inferred width `w` (a leaf's own type is not consulted separately) |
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
side (an "assignment"): there, the *other* side is computed at `W` and then cast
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
its own is the assignment truncation described above:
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
an assignment keeps its truncating outer cast. Three details of the printed
form are worth knowing:

* A constant sum, product or shift left is not folded while the mode is
  on, so `n { 16 }:bv[8] * { 16 }:bv[8]` prints the product itself instead
  of `0`, and `n { 1 }:bv[8] + { 1 }:bv[8]` the sum. Inside an atom the
  same product is computed exactly: `n { 16 }:bv[8] * { 16 }:bv[8] <=
  { 200 }:bv[8]` is `F` with the mode on and `T` without it, while
  `n x:bv[8] = { 16 }:bv[8] * { 16 }:bv[8]` is `x = 0` in both modes,
  because an assignment truncates the exact 256 back to 8 bits.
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
stored at theirs: an output equation is an assignment, so the value that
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

  modular                        ->  o1[0] := 240                (240 * 16 = 3840 wraps to 0)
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
  saturating idiom `min(i2, i1')` from the previous section does not mean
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

**Cost.** The mode is inert — identical performance — when off. When on,
a ground or lightly-quantified spec runs about as fast as the default mode;
widening one atom's arithmetic by a few dozen extra bits is cheap for CVC5.
Quantified nonlinear arithmetic is a different story: doubling the width of
a product inside a quantifier can turn a query that is answered into an
intractable one, e.g.
`valid all x all y ((x:bv[64]*y:bv[64])/y = x || y = {0}:bv[64])` answers in
a few seconds in the default mode but does not finish in five minutes
once widened to bv[128]. The mode is at its best for executable specs and
ground or lightly-quantified reasoning; deep quantified nonlinear
arithmetic may need the cap, or restructuring the specification, to stay
tractable.

The guard idioms from the previous section are for the default mode. With the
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
' > (bv[n]) > & > ^ > | > !& > !^ > !| > { %, *, / } > { -, + } > { <<, >> } > fex > fall
```

`(bv[n])` stands for every cast, `(int[n])` and `(f32)` too. The three groups in braces are shared precedence levels: `%`, `*` and `/` sit
together at one level, `-` and `+` at the next, and `<<` and `>>` at the last.
Operators of one level chain left to right, so `a + b - c` parses as
`(a + b) - c` and `a * b / c` as `(a * b) / c`. Parenthesize whenever the
intent is not obvious.

## **Functions and predicates**

Another key concept in the Tau Language are functions and predicates. They are given
by the following grammar where `function_def` defines the syntax for a function
and `predicate_def` defines the syntax for a predicate:

```
function_def      => function ":=" term
function          => name [ "[" index ("," index)* "]" ] "(" [ variable ("," variable)* ] ")" [":" type]
predicate_def     => predicate ":=" formula
predicate         => name [ "[" index ("," index)* "]" ] "(" [ variable [":" type] ("," variable [":" type])* ] ")"
```

where `name` is the name of the function or predicate (it has to be a sequence of
letters, digits and `_`, starting with a letter), `formula` is one formula as in
[Tau specifications](#tau-specifications), without definitions of its own, `type` is the type of the arguments or
the function itself (as considered in [Type System](#type-system)) and `index`
is a non-negative integer or a variable or a variable minus a positive integer, i.e.:

```
index => integer | variable | variable "-" number      -- a negative integer is refused
```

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
`x:sbf = 1`. A parameter without a type, or typed `tau`, reads it as `tau`.
An annotated constant keeps its own type: `peq(x:sbf, 1:bv[4])` is refused,
as `x:sbf = 1:bv[4]` is.

A specification can carry definitions of its own, written before its main
formula. A later definition of a head there replaces an earlier one, and two
heads that differ only in the names of their parameters are one head. A
specification's own definition of a head is nearer to its calls than a
definition of the same head given in the REPL session (see
[Functions, predicates and input/output stream variables](#functions-predicates-and-inputoutput-stream-variables))
or registered through the API (`get_definition`), so its calls reach its own
definition: after `rd_z(x) := x = 0` in the REPL,
`sat rd_z(x) := x = 1. rd_z(1).` gives `T`.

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
head is matched by the text of a call's arguments, so a call whose arguments
there are closed terms chooses its rule by their text (`h(0, 0)` takes
`h(x, x)`, `h(0, 1)` the catch-all). A call with different arguments there, one of which holds a free
variable or a stream read (`h(a, b)`, `h(i1[t], 0)`), or a term binder (`fall
x x`, which is `0` under another text) or an operator
(`hemi({p} -> {q})({p})`, which is `{q}`), is refused, whatever the order of
the rules (`h(a, a)` takes `h(x, x)`): which rule applies to it depends on the value of the argument, which
its text does not show. So is a call of another definition that passes such
an argument on to such a head (`q(z)` under `q(x) := h(x, 0)`), or whose body
calls such a head with a variable of its own (`q(x) := all y h(y, x)`).

When the heads of two rules match a call, the more specific head applies,
whatever the order of the definitions: `f[0](x)` before `f[n](x)`, `h(x, x)`
before `h(x, y)`. In general the head with fewer relative indices applies,
then the head that repeats more parameters, and on a tie the one defined
first.

A call that no definition applies to, such as a call of a name with no
definition, has no meaning. Every command that decides a formula (`sat`,
`unsat`, `valid`, `lgrs`, `realizable`, `unrealizable`,
`unrealizable_core`, `explain`, `ltl`, `run`, `tau gen` and `tau compile`, and
the API's decisions, revisions and preferences) refuses it with
`unresolved function or predicate symbol: no definition applies to it`,
naming the call, before it decides anything:
`realizable G (i1[t]:bv[8] = 1 -> F q(o1[t]:bv[8]))` gives that error for
`q(o1[t]:bv[8])`. For a call that stands as a value, as in `sat f(0) = 1:sbf`, the
message names both ways out: define `f`, or bind it as a function with `ex f` or
`all f`. So is a call without an index whose definition asks for the same call again:
the message for `q(x) := q(x) && x = 0` says that the definition `needs the value that
it defines`, and that for `q(x) := q(x)` that the expansion comes back to a form it had.
`solve` refuses such a call only where the name has definitions of
another form, where the call stands as a formula, and where it has an index, a
fallback or no arguments; any other applied name without a definition is a free
function there, one of the unknowns. The transformations
(`normalize`, `qelim` and the normal forms) keep the call as it is, since a
definition given later may still apply to it.

`normalize` and `qelim` eliminate a quantified element from the arguments of such a
call. A function is read as a Boolean function of its arguments, which is given by its
values where they are 0 and 1, `g(x) = g(1) x | g(0) x'`, whatever values these are.
The answer then holds for every later definition that is a Boolean function too. One
that applies an operator to an argument, as in
`g(x:sbf):sbf := hemi({p}:sbf -> {q}:sbf)(x)`, or a recurrence that does not settle
need not be: give it before the question.
So `qelim ex b:sbf g(b) = a` gives `a g(0)' g(1)' | a' g(0) g(1) = 0`: a lies between
the meet and the join of the two values. In a formula where this is done, every call
of the function is written so, at the arguments that a quantified element reaches in
one of them. A call stays as it is, and its quantifier with it, when it is of a
predicate, which its values at 0 and 1 do not give, of a function of a type with
arithmetic such as `bv[n]` or without a complement such as `qlt`, or of a function
with quantified elements in more than 6 arguments, or when it has a `fallback`.

A definition is a formula, true or false (`p(x:sbf) := x = 0`), or a value
(`f(x:sbf) := x'`), and a call of it stands where one of its kind can:
`sat ex y:sbf p(y)` and `sat ex y:sbf f(y) = 0`. The other way round is
refused: `sat ex y:sbf p(y) = 0` with "its definition is a formula, true or
false, and the call stands where a value is expected", and `sat ex y:sbf f(y)`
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
The rule one must follow is that the `index` at the right-hand side of `:=` is not bigger
than any `index` on the left. A rule with several fixed indexes compares them with
those of a call in order, up to the first that differs: `g[0,0](x) := g[0,1](x)`
reads a later state and is refused, while `g[1,0](x) := g[0,1](x)` reads an earlier
one. No index of a rule's head may be shifted (`g[0,n-1](x)` is refused).
Such a definition is kept, and a command that calls it is refused with the
error; a command that calls none of these relations is answered as before.
Every variable index in the body of a definition must be bound by an index in
its head: `f(x) := r[n](x)` is refused with "Definition cannot use the relative
offset: its head declares no offset to bind it", so give the head an offset,
`f[n](x) := r[n](x)`, or use a fixed index.
For a rule with a relative index, the index on the left is
the lowest one the rule applies at: the first from which every step back stays at 0 or
above and that no initial condition takes. With `f[0](x) := F`, the rule
`f[n](x) := g[2](x)` is refused with "a recurrence relation depends on a future state",
and `f[n](x) := f[0](x)` without the initial condition is refused with "a relative
recurrence rule reads its own fixed index". In addition, there must be no circular dependency among the
recurrence relation definitions in use at one index: `f[n]` may call `g[n-1]` while `g[n]`
calls `f[n-1]`, but `f[n]` calling `g[n]` while `g[n]` calls `f[n]` has no normal form,
and a call of it is refused with "definition expansion oscillates without reaching a
normal form". So is a call whose expansion comes back to a formula it had. An
expansion that keeps growing instead runs until the `time-limit` or the
`memory-limit` of the command is reached (`-P, --max-def-passes` is retired and
has no effect).

Furthermore, we support the calculation of a fixpoint of a defined recurrence relation during normalization.
The syntax is to call a defined recurrence relation as
```
name "(" [ term ("," term)* ] ")" [":" type] [ "fallback" fp_fallback ]
```
hence, omitting the `index`. For example, using the recurrence relation `h` from above,
we can call the fix point by typing into [REPL](#the-tau-repl) `normalize h(x,y,z,w)`.
A relation with a type takes it on the call: after the `rotate` rules above,
`rotate(x,y,z):sbf` is a fixpoint call, while `rotate(x,y,z)` is refused with "the
call disagrees with the argument types of its definition".
The calls in the arguments of a fixpoint call are expanded first: after
`c(z) := z'`, `normalize h(c(x),y,z,w)` is `normalize h(x',y,z,w)`. A fixpoint
call that a rule brings in, as `w[n](x) := s[n-1](h(x))` does, counts with its
value as well when the steps are compared. When the steps loop at a call of a
name that has no definition, the fixpoint call is kept as written, a `fallback`
value included, and a command that decides refuses it: a fallback stands for a
loop, not for a name that means nothing.
The call of a relation with several indexes follows its first index, its other
indexes at 0: after `g[0, 0](Y) := Y = 0` and `g[n, 0](Y) := g[n-1, 0](Y)`,
`normalize g(Y)` gives `Y = 0`, the value of `g[i, 0](Y)` at every `i`.
A call with an index and a `fallback` clause is refused, and so is a fixpoint
call of a relation with initial conditions only, or of a cyclic one.

Not all recurrence relations have a fixpoint. The enumeration of the successive
steps may instead enter a loop, and the optional `fallback` clause says what to
return in that case:

```
fp_fallback => "first" | "last" | term | local_spec
```

* `first` returns the step at which the loop was detected,
* `last` returns the step just before it, and
* any term or formula returns that value verbatim (it must have the same type as
  the recurrence relation).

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
give T), the enumeration decides as before, and when they do, it stops with
an error that names it. A call a rule makes may have several indexes that
move with the step: with `g[0,m](Y) := Y = 0` and `g[n,m](Y) := !g[m,n-1](Y)`,
`f[n](Y) := g[n,n](Y)` reads `g[n,n-1](Y)`, which reads `g[n-1,n-1](Y)`, and
`normalize f(Y)` gives `Y = 0`. The calls the enumeration
follows are bounded by the `time-limit` and the `memory-limit` of the
command, as its steps are: a recurrence whose calls reach back to ever more
values, such as `g[n,m](x) := g[n,m-1](x)` read at `g[n,n](x)`, runs until one
of them is reached.

Two steps of a predicate repeat when they are equal at every time point of every
trace, however they are written. Equal at time 0 is not enough:
`(o1[0]:sbf = 1) && G ([t > 0] -> o1[t]:sbf = 1)` and `G (o1[t]:sbf = 1)` say the same there
and differ at a later time point, where only the first still asks for `o1[0] = 1`, so a
recurrence that alternates between the two enters a loop. With
`r[0](x:sbf) := o1[t]:sbf = x` and `r[n](x:sbf) := once r[n-1](x)` the fixpoint is
`once (o1[t] = x)`, the value from step 1 on, and with `r[0]() := [t < 2]` and
`r[n]() := r[n-1]() || [t < 2]` it is `[t < 2]`.
Steps with a temporal operator or a time constraint are compared over the traces with a
bounded amount of work, which is counted, not timed, so that the answer is the same on
every machine. A rule that looks further at each step, such as
`r[n](x:sbf) := F (o1[t]:sbf = 0 && F (o1[t]:sbf = x && r[n-1](x)))`, has no two equal
steps at `x = 1`: the comparisons come to that bound, and the call is refused with
"the equivalence could not be decided". Over infinite traces a comparison can read a value
before time 0, as `o1[t-1] = x` does at time 0. Two steps that differ, but are equal when
every such comparison is false there or when every one is true, are not decided either.

If no `fallback` clause is given, the default is `0` for functions and `F` for
predicates. For example:

```
normalize h(x,y,z,w) fallback last
```

Apart from these comparisons over the traces the enumeration of successive steps has no
cap of its own: a recurrence whose steps reach neither a fixpoint nor a loop runs until the `time-limit` or the
`memory-limit` of the command is reached, and the answer names that limit (see
[REPL options](#repl-options)).

It should be noted that recurrence relations in the Tau language are a conservative extension,
meaning that they do not add to the general expressiveness.

### Known recurrence relation limitations

- **Comparing values that read calls no rule resolves**: the fixpoint
  enumeration, and the equalities and equivalences the normalizer decides,
  compare two values for every meaning of the calls that no rule resolves
  (such as `g[0](x)` of a recurrence with no base rule). A call of a
  function is read as a Boolean function of its arguments,
  `g(x) = g(0)x' | g(1)x`, with any values at the corners `g(0)` and `g(1)`.
  This is exact, and decides, when every such call is of a function (not of a
  predicate) of a type with a complement (not `qlt`), with at most 6
  arguments, each of the call's own type and holding no call; when no
  quantifier or temporal operator is in the two values; and when no rule
  fixes the relation at some arguments. Over a type with arithmetic (`bv`),
  whose functions need not be Boolean, it decides only that two values
  differ. So with
  `g[n](x):sbf := g[n-1](x)`, `f[0](x):sbf := 0` and
  `f[n](x):sbf := g[n](0) & g[n](1)'`, `normalize f(y:sbf)` gives
  `g[0](0:sbf) g[0](1)'`. Outside that fragment the comparison tries the
  calls as values of their own, as constant functions and as projections
  onto one argument; when none of these settles it, the command stops with
  the error "the equality could not be decided: the two read calls no rule
  resolves, and no meaning of those calls tried tells them apart" (or "the
  equivalence ..."), which names the two values and the reason the calls
  are not read exactly. This is a gap in Tau, not an error in the
  formula.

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

`stream_variable => name "[" (index | variable "+" number) ["*"] "]"`

where `name` is a sequence of letters, numbers and `_` starting with a letter, and
`index` is defined in subsection
[Functions and predicates](#functions-and-predicates); `variable "+" number`
reads ahead. Hence, `o1[t]`, `i1[t]`, `sensor[t]`, `log_out[t-1]` and `o1[t+1]`
are all valid stream variables. A negative position, `o1[-1]`, is refused
outside an update and the text of a `:tau` constant (see
[Pointwise revision details](#pointwise-revision-details)).

A `*` after a fixed position or a shifted index (`o1[3*]`, `o1[t+1*]`,
`o1[t-1*]`, not `o1[t*]`) marks a weak read. It matters only where the read falls
outside the trace: past the end of a finite trace or before step 0. Over finite
traces a plain read makes its comparison false there, and a starred one true (see
[Finite traces (LTLf)](#finite-traces-ltlf)). On infinite traces a read ahead or
at a fixed step has a value, starred or not.

A starred read before the current step (`o1[t-k*]`) makes its comparison
true at the steps `t < k`, where the step it reads does not exist:
`G(o1[t] = o1[t-1*])` is `G([t < 1] || o1[t] = o1[t-1])`, so `o1[0]` is free
and `o1` keeps its value from there on. With the plain read `o1[t-1]` the
statement depends on a missing sample at step 0, and is refused (see
[Lookback initialization](#lookback-initialization)). A plain read of a
missing step decides the comparison whatever its starred reads give. `!=` is the
negation of `=`, so `o1[t] != o1[t-1*]` is false at step 0, as `!(o1[t] = o1[t-1*])`
is, and `G(o1[t] != o1[t-1*])` is `F`; on a type with an order so are `<=` and
`>=`, the negations of `>` and `<`. An interval is its two comparisons, each with
its own reads, and a test of floating-point values (`signbit(o1[t-1*])`) is
true there like `=`. Under `overflow off` the condition that a divisor is not 0
belongs to its comparison, so `o2[t] / o1[t-1*] = 1` is true at step 0. For a
comparison that holds at the steps `t < k`, write them:
`[t < 1] || o1[t] != o1[t-1]`. A formula that `sat`,
`realizable`, `run` or
another decision takes over infinite traces reads the star so, and so does an
update of a run (see
[Pointwise revision details](#pointwise-revision-details)), where a starred
fixed step before the update (`o1[-3*]`) is read too.

Elsewhere over infinite traces (a `{ }` constant, a
specification with semantic operators, a definition, a formula stored in the
history) a clause starts at its deepest lookback, starred or not (in a
constant over infinite traces it starts at step 0 and reads the past, see
[Lookback initialization](#lookback-initialization)), and the star
is read only where the step it reads is there all the same: where
its comparison, or the body of the `always` statement that holds it (with no
temporal operator in that body, and not inside `S`, `T`, `O`, `H` or a
definition), reads `k` or more steps back with a plain read. There it reads as
`o1[t-k]`: `G(o2[t-1] = 1 && o1[t] = o1[t-1*])` is
`G(o2[t-1] = 1 && o1[t] = o1[t-1])`. Any other starred lookback is refused
there, since the star would move the start of its clause; so is a starred
negative position outside an update.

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
file from/into which to read/write (always in double quotes, as in `file("log.tau")`; a file name
holds no `"`, so several file stream definitions fit on one line).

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
`i2[0] : bv[3] := {3}`. It is the value of that read alone, whatever the run asks for when it comes,
in any order and ahead of its step, and it is left unused when the step does not read the stream.
Such a line ends a value above it that is not finished, one that misses a bracket: that value is
refused and asked for again, and the lines after it keep their steps.

After a step that reads no console value a run without a number of steps asks whether to go on:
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
skipped or read as another value, since each belongs to its step. From the console, the value is
asked for again.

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
A command that decides or runs a formula refuses a free variable and names it:
`sat`, `unsat`, `valid`, `realizable`, `unrealizable`, `unrealizable_core`,
`explain`, `ltl`, `run`, a spec file, `gen` and `compile`. Bind the variable with a
quantifier, or write `<:x>` for an uninterpreted constant. In a formula over time
`<:x>` is one value for the whole trace, and `always (ex x ...)` a value for each step.
In front of a temporal operator, `all x always ...` and `ex x sometimes ...` mean the
same as with the quantifier inside (see [Semantics](#semantics)), while `ex x always ...`
and `all x sometimes ...`, one value for all steps, are decided for a type with
finitely many values, such as `bv[2]` (where Tau finds no shorter way it tries every
value, which can take minutes for a type of 16 values or more), and for any type
where the formula names the value: in `ex x (x != 0 && always o1[t] = x)` it is
the value of `o1`, which keeps it from step 0 on. Where it names none, the value can still be
one that serves every step, or one that a program or the inputs name at step 0 (see
[Known LTL limitations](#known-ltl-limitations) for what is left).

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
| `sat ex x:sbf always o1[t]:sbf <= x` | `T`, the greatest `x` serves every step |
| `sat all x:sbf sometimes i1[t]:sbf = x` | `F`, the inputs can miss a value |

The check reads the formula as written, with the definitions it calls, so a
variable that simplification would drop (`x = x`) still counts. A `{ }` constant of
type `tau` is folded when it is parsed: a variable that folding removes there is
not reported, as it cannot change the answer. The other commands take open
formulas: `solve` finds values for the free variables, and `n` and the other normal
forms keep them.

### Uninterpreted constants

Finally, we also have uninterpreted constants. An uninterpreted constant is a
constant symbol of the signature, not a variable: nothing quantifies it over
its values, neither existentially nor universally. Binding one is refused:
`ex <:c>:sbf ...`, `all <:c>:sbf ...` (and `fex`, `fall`) and a definition head with
`<:c>` as a parameter (`p(<:c>) := ...`) give the error "The constant <:c>
cannot be bound by a quantifier" (or "as a parameter of a definition"); use a
variable.
The syntax is mentioned above in subsection [Boolean functions](#boolean-functions).
The names on both sides of the colon together name the constant, so
`<foo:c>` and `<:c>` are two different constants. Neither name is a type:
`<y:sbf>` is the constant named `y:sbf`, typed by its context like
any other term (`<y:sbf> = {1}:bv[8]` makes it a `bv[8]`), and a type, when
given, follows the `>`, as in `<:c>:sbf`.
The appearance of an uninterpreted constant within a Tau specification keeps the specification
closed. Note that when executing a specification containing uninterpreted constants
they are currently assigned a default value in a suitable way and the specification
is then executed with those assignments. A named point `{c}:qlt` of the type
`qlt` is the constant `<:c>:qlt` (see the type `qlt` below).

An uninterpreted constant is one symbol for the whole query: inside a
constant of type tau, at any depth and in the bodies of its definitions, it
denotes the value it denotes outside. Once that value is fixed, a tau
constant that reads it is empty or not, so `{ <:c>:sbf != 0 }:tau != 0`
says `<:c> != 0`, and the formula around the block reads it as that
condition:

```
tau> sat <:c>:sbf = 0 && { <:c>:sbf != 0 }:tau != 0
%1: F
tau> sat { <:c>:sbf != 0 }:tau = 0
%2: T
```

It has one type too. An untyped use inside a block takes the type the
formula around it, another block or a definition the command calls gives
the same name, as an untyped use in an atom takes the atom's type: in
`sat <:c>:bv[1] != 0 && { <:c> != 0 && <:c> != 1 }:tau != 0` the constant is
a `bv[1]` inside the block, which no value makes nonempty, so the answer is
F. Two different types for one name, in a block or out of it, are a type
error. The type holds in one command: the commands of one input line may
give one name different types, as `sat <:c>:sbf = 0. sat <:c>:bv[1] = 0`
does.

A block that reads no stream, no time point and no temporal operator is 1
when its formula holds at the value of the constant and 0 otherwise, so a comparison that reads it is the case split on
that formula: `<:c>:tau = { <:c>:tau = 0 }:tau` is unsatisfiable, since the
block is 1 at `<:c> = 0` and 0 at every other value.

The same case split applies to a condition on the constant alone inside
a temporal formula. For example,
`sat <:c>:tau = { G (o1[t]:bv[1] = 0 && <:c>:tau = 0) }:tau` gives F.
At zero the block contains the program that always writes zero. At every
other value the block is empty. Neither case gives equality.

A value written to a stream can itself read the constant. For example,
in `{ o1[0]:tau = { o2[0]:bv[1] = <:b>:bv[1] }:tau }:tau` the inner
value uses the same bit as the rest of the query. The two values obtained
by putting 0 and 1 for that bit cover every possibility.

For a block with streams, the condition is computed for the part without
streams, and
for a block whose part with streams is nonempty for every value of the
constant or for none. A block that reads the constant together with
streams and is nonempty for some values only gets its condition too: over
a type with finitely many values (a bitvector narrower than 64
bits while `bv-widening` is off) the part with streams is decided at each
value; over `qlt`, at one value of each order type the constant takes over
the other constants of the block and 0 (`{ always (o1[t]:qlt > <:c>:qlt &&
o1[t]:qlt < {2}:qlt) }:tau` is empty exactly for `<:c>:qlt >= {2}:qlt`);
over `str`, at each string and constant the block names and at one other string;
and over any other type, a bitvector under `bv-widening` among them
(`{ always (i1[t]:sbf & <:c> = 0) }:tau`, nonempty only for `<:c> = 0`),
the data game of that part, which holds the constant at one value for the
whole play, gives the values it has a program for. A `qlt` constant beside
a constant of another type with infinitely many values is read at one value
of each of its order types, and at each the other constant gets its
condition as above. Where none of these
gives an exact condition, the block is not supported yet: a decision that
needs its condition answers `UNKNOWN`, its message naming the step that
gave none. A run whose specification keeps
such a block, or a block that reads a constant beside an output
(`o1[t]:tau & { always (i1[t]:sbf & <:c>:sbf = 0) }:tau != 0`), plays the
game of the specification: the game reads the condition the block places
on the constant as the condition of a class, the run takes the values of
the constants from those the game is won for, puts them into the blocks
too, and plays the specification with them (here `<:c>:sbf := 0`). An update is declined when
a block that reads a constant the update brings is compared with a stream, or when that
constant has a type with infinitely many values. Neither is a condition given
where the part with streams reads a constant of a type with infinitely
many values, or a `qlt` constant whose
order types are not listed: there the answer is `UNKNOWN` too. Any other
constant of a type with infinitely many values is held as one value fixed
at step 0 on every path. A complement or union of sets over inputs that reads it
is decided as above, when it is nonempty for every value or by the
condition of its data game.

A formula that reads no stream, no time point and no definition, only
constants, has one value at every step: `U`, `R`, `S` and `T` of such
operands are their right operand (`T U (<:c>:qlt = {2}:qlt)` is
`<:c>:qlt = {2}:qlt`), and `φ W ψ` is `φ || ψ`.

A constant is one value for the whole run, which a run fixes once,
before the first input (one folded out of the specification, see below,
when an input first names it). A specification the game decides, one with a
liveness part or another full LTL operator, keeps each constant as one
symbol: the game is decided for every value of the constants at once, and
`realizable` asks whether some value lets the system win.
`(G o1[t]:sbf = <:c>) && (F o1[t]:sbf = 0) && (F o1[t]:sbf = 1)` is
unrealizable, since no one value is both 0 and 1. `run` chooses the values
before the first step, from those the game is won for, prints them
(`<:c> := ...`) and plays the specification with them.
The values are chosen with the conditions of the blocks of the
specification in them: `run` of a specification with
`{ <:c>:bv[8] != {0}:bv[8] }:tau != 0` gives `<:c>` the least value other
than 0, `{ 1 }:bv[8]`. Over `sbf` and `tau`, whose values have no order
of their own, a constant takes its type's zero when the conditions allow
it, else the least value they allow in a fixed order that reads only the
conditions: the atoms of the type's constants in them (for `sbf`, their
variables, by name) cut the values into the rows of a truth table, and a
value that leaves out the first row where two values differ comes first.
Over `sbf` this is the canonical order of its values, so
`<:c>:sbf != 0 && <:c> != {a}:sbf` gives `<:c> := { a' }:sbf` in every
session, and the same block over `sbf` gives 1. When no value made of those rows
is allowed, each row is cut in two by a new atom (`x1` when the
conditions name no atom: `<:c>:sbf != 0 && <:c> != 1` gives `x1'`).
The search reads the rows a block at a time and has no cap on the
atoms: the command's time and memory limits bound it. A run reads its inputs
and updates at the values
it has chosen, each constant of the specification at its value, one that
no part of it constrains at its type's default. A constant that only the
text of the run names, because normalization folded it out of the
specification, takes that default when an input of type `tau` first names it, and keeps
it for the rest of the run (a named point typed to a `qlt` stream is refused then, see
[`qlt`](#qlt--ω-categorical-dense-linear-order)). A constant keeps the type the run gives it:
an input or update that names it with another type, `tau` when it gives
none, is refused with a type error that names the constant and both types,
such as `<:c>:tau in the input, <:c>:sbf in the run`. A `{ }` block of an input
that reads a constant of the run is decided at the run's value, and so is
a definition of the session that an input calls. A constant that the run does not
hold has one value in the whole of the input that names it. A comparison of values, one of
which reads it inside its braces, is the condition that it places on the constant, however
the values are joined, unless it also reads a stream outside the braces. As an update,
`{ G o3[t]:bv[2] = <:c>:bv[2] }:tau & { G o3[t]:bv[2] = {2} }:tau != 0 && G o2[t]:bv[2] = <:c>:bv[2]`
gives `<:c>:bv[2] := { 2 }:bv[2]` and plays `o2 = 2`. An input for which such a condition
cannot be given is refused, and asked for again. A constant that an update
of a run of the game brings is chosen once, at the revision, in the same
way, from the values the game of the revised specification, played from
that step, is won for, and the run keeps it. An update whose game is lost
for every value is unsat; one whose game is not won from the values already
played with the value chosen is not performed, since other values are not
tried.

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
Boolean algebras among these, with a type such as `bf[2]<bv[8]>` or `sbf[2]`; see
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

In the case of functional recurrence relations (as all arguments must have the
same type) the syntax is as follows:

```
f(x) : tau := ...
g[n](x, y) : sbf := ...
```

In the case of predicate recurrence relations, the syntax is different as each argument
can have its own type. The syntax is as follows:

```
p(x : tau) := ...
q[n](x : sbf, y : tau) := ...
```

In general, if no type information is present, the default type `tau` is assumed. A
function bound by `ex` or `all` has no default (see [Types](#types)).

A call of a predicate takes no type from its definition: an argument that its
context leaves untyped is `tau`. After `p(x : sbf) := x = 0`, `p(a)` is refused
with "the call disagrees with the argument types of its definition", while
`p(a:sbf)` and `p(a) && a = {x}:sbf` are accepted. An indexed call of a function,
`g[1](a, b)`, takes the type of the function, and a fixpoint call takes the type
written on it (see [Functions and predicates](#functions-and-predicates)).

#### `tau` — atomless Boolean algebra of sets of programs

`tau` is the type of Tau specifications, each read as the set of programs
that realize it. The element `{ S }:tau` is the set of programs that
satisfy the specification `S` on every input sequence. `{ T }:tau` (also
`1`) is every program, and `{ F }:tau` (also `0`) is none. Inside the
braces, a specification is written as anywhere else, with `!`, `&&`, `||`
and the temporal operators, and with `-`, `&&&` and `|||` at its top level.
A term of type tau combines values with `'`, `&`, `|` and `^`, which are the
complement, intersection, union and symmetric difference of sets of
programs (see
[Program-level combination of specifications](#program-level-combination-of-specifications)):

```
{ always o1[t]:sbf = i1[t]:sbf }:tau     # the programs that copy i1 to o1
{ T }:tau                                # every program (1)
{ F }:tau                                # no program (0)
{ always o1[t]:sbf = 0 }:tau | { always o1[t]:sbf = 1 }:tau
                                         # { (always o1[t]:sbf = 0) ||| (always o1[t]:sbf = 1) }:tau
{ always i1[t]:bv[1] = 0 }:tau'          # every program: none keeps an input at 0
```

A value is 0 when its specification is unrealizable and 1 when it is
valid. Two values are equal when the same programs realize them, so
deciding a comparison of tau values plays a synthesis game. The formula
connectives are not operations of this algebra. With them and the zero of
unrealizability, tau values are no Boolean algebra:
`{ always i1[t]:bv[1] = 0 }:tau` and `{ sometimes i1[t]:bv[1] != 0 }:tau`
are each 0, while the constant of their disjunction is not. An untyped
Boolean term has type `tau` (see [Constants](#constants)).

`tau` is atomless: every nonzero value has a nonzero proper part. The
splitter takes it by a condition on an output stream that the value reads or, when none
serves, on a new one, `o__split<n>`, so a value that `solve` or `run` prints may mention
such a stream (see
[Atomlessness and split streams](#atomlessness-and-split-streams)).

#### `qlt` — ω-categorical dense linear order

`qlt` represents the first-order theory of the rationals under `<`: a dense
linear order without endpoints.  This theory is ω-categorical, decidable, and
admits quantifier elimination, which is why tau-lang supports it.  `qlt` is
not a Boolean algebra: its quantifiers are decided by qlt's own elimination
(`qlt_omcat_qe`), not by the Boolean-algebra pipeline.

A `qlt` value is one rational number.  A constant is a rational, for
example `{1/2}:qlt`, or a name in braces.  A number, and a quotient of two,
needs no braces: `x:qlt < 1/2`, `x = 5` and `x = 0.45`, and here `0` and `1` are
the rationals 0 and 1.  A negative one and an exponent do, and under `overflow
off` a quotient does too:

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
`{123456789012345678901234567890}` are exact.  An exponent beyond 10000 is a
parse error.  A bare `0` or `1` in a `qlt` term is the rational, the same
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
without `b` the answer is `x := 15`, `y := 6`.
Values that an atom relates across types, as a cast relates two widths of
bitvectors, are solved together and follow the same order:
`solve --max ((bv[8]) x:bv[4] = y:bv[8])` gives `x := 15` and `y := 15`.
A formula that folds to `T` constrains no variable, in any type: plain `solve`
prints an empty solution block, and every value is a solution. With `--min`
or `--max`, a variable of a Boolean algebra or a bitvector type that the
simplified formula does not constrain takes the least or greatest value of its type:
`solve --max (b:sbf = b)` gives `b := { 1 }:sbf`.
`always o1[t]:qlt != o2[t]:qlt` runs as `o1 := 1`, `o2 := 0`.  When no
strategy exists, `run` refuses the specification: as unrealizable when the
game decides it, and with `Tau specification is unsat` when its `always` part
alone does, as for `always i1[t]:qlt < {1}:qlt`.

A named constant `{c}:qlt` is the uninterpreted constant `<:c>:qlt` (see
[Uninterpreted constants](#uninterpreted-constants)): one rational, a
constant symbol whose value belongs to the model, and printed `<:c>:qlt`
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
(one name is one constant of one type), a name of the specification that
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
predictable; it is no password.

Where an output must repeat one of several strings, the program takes the first it may take
of: a literal, an input of this step, an earlier value, another output of this step. Of two
literals the shorter comes first, of two streams the one with the shorter name, then the
alphabet: `always (o1[t]:str = i1[t]:str || o1[t]:str = i2[t]:str)` gives `i1`, whichever text
is shorter. If it matters which one is taken, say it in the specification
([the rule](docs/design/strings.md#which-string-a-program-gives)).

On a stream a string is typed with its quotes, or by its bytes as `#x00ff`, one to a line and
without the braces and the type. It is printed the same way. The empty string is a string
like any other, so a program that has nothing to say at a step says so on a `bv[1]` output
beside the text, as `shown` does in the example below.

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
and integer endpoint syntaxes are accepted, plus `-inf`/`+inf`; a literal
whose exponent is past 10000 is rejected.  An endpoint prints as an integer,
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
   equalities → full-dimensional cells).  This is the defining property of an
   atomless Boolean algebra.
4. **1D reduction**: when d = 1, H_{w,b} gives exactly the half-open intervals
   `[a, b)` of `qint`.

Elements are formula trees of canonical halfspaces combined with Boolean
operations (&, |, ~).  Emptiness checking asks cvc5 (QF_LRA) whether each
conjunctive cell of the DNF expansion is feasible.  The halfspace coefficients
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
allocate; any other is allocated as asked. The cells of a normal form and the DNF clauses of a
split are not capped either: the splitting ends by itself, on the finitely many
boundaries the constant reads, and only the `time-limit` and `memory-limit` of
the command stop it earlier. The options `hsb-max-dimension` (a parse error
past 4096) and `hsb-max-dnf-clauses` (UNKNOWN past 1048576 cells), which used
to cap them, are retired: they stay settable (`--hsb-max-dimension`, `set
hsb-max-dnf-clauses`, `TAU_HSB_MAX_DIMENSION`) but have no effect.

**Parsed constant syntax.** The `parse_hsb` function accepts:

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

The test suite (`src/boolean_algebras/hsb/tests/test_hsb.cpp`) covers halfspace construction, cell feasibility,
complement closure, splitter, Boolean combinations, parser, dispatcher
integration, and LTL(hsb) realizability.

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

The Tau Language has a type inference system which infers types of all elements
that are not explicitly typed and detect type mismatches.

The inference system is based on a union-find data structure
and works by unifying types of elements appearing together in the same context.

Moreover, the inference system is scoped, i.e. types inferred within a certain scope
do not leak outside of that scope (unless the element is scoped in an outer scope).
For example, argument types inferred within a function definition do not leak outside of
that function definition.

Among others, we have the following scopes:

1. global scope: the scoped elements are untyped variables and streams of the formula,
2. recurrence relations definitions: the scoped elements are the arguments of the
recurrence relation (everything is resolved taking into account those type arguments):
variables, streams and constants,
3. existential and universal quantifications: the scoped elements are the
quantified variables, and
4. atomic formulas: the scoped elements are constants appearing in the atomic formula.

Depending on the scope, we also merge the types of the different elements to be typed:

1. untyped variables and streams in the global scope are assigned the default type `tau`,
2. in a recurrence relation definition:
      - in the functional case: everything is typed according to the type of
      the recurrence relation: argument variables, constants, streams,...
      - in the predicate case: everything is typed accordingly to the involved
      argument types: variables, constants, streams,...
3. in an existential or universal quantification:
      - the quantified variable is typed accordingly to the type inferred in the
      quantified formula,
4. in an atomic formula:
      - everything is merged together and typed accordingly: variables, streams,
      constants,...

If we have no type information, the default type `tau` is assumed.

An argument of a predicate call that is a bare `0` or `1` takes the type of
the definition's parameter at its position (see
[Functions and predicates](#functions-and-predicates)), and an uninterpreted
constant has one type in a whole command or program, inside its constants of
type tau too (see [Uninterpreted constants](#uninterpreted-constants)).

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

An individual member is reached with the `.` operator: `p.a` is member `a` of
`p`. Member types may themselves be tuple types, nesting to arbitrary depth,
and a member path then chains accesses: `s.line.p.a`. Member-wise expansion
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

A key may be quoted (`{ "a": "1", "b": "0" }`); a member's value is always
quoted. Write a double quote inside a value twice. For example,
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

A read `x[t-k]` at a step `t < k` asks for a value before step 0, which
does not exist. Every statement of a specification that a decision or a
run takes starts at step 0, and such a read is decided as
[Lookback initialization](#lookback-initialization) says. Before that rule,
a clause started at its deepest lookback instead. That older start is
still used where that section says, and `explicit` writes it out.

A read does not depend on that choice when the formula *covers* it: on the
way from the top of the formula to the read, a time constraint makes sure
that `t >= k` wherever the read matters. `G ([t > 0] -> o1[t-1] = 0)`
covers its read, and so do `G ([t > 0] && ...)`, `G ([t < 1] || ...)` and
`always ([t > 0] -> sometimes o1[t-1] = 0)`, since a future operator and a
quantifier keep the bound. A past operator does not keep it, because its
operand is read at earlier steps: write the guard inside it, as in
`G H ([t > 0] -> o1[t-1] = 0)`. Fixed positions (`o1[3]`), reads at `t`
and forward reads (`o1[t+1]`) need no cover. All time variables name the
same step, so `[s > 0]` covers `o1[t-1]` too. The formula `φ` of a semantic
negation `-φ` is a specification of its own: its reads are covered only by
a guard inside it, and they do not move the start of the statement around
it. `explicit` writes the starts of `φ` into it as guards, as it does for a
specification, and a statement that holds `-φ` is guarded, never shifted,
since a shift would change `φ`.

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
part. `valid` reads a formula by the clauses of its negation, so a formula
given to `valid` takes `explicit_valid`, which swaps every polarity. The
operand of a past operator is asked from its own deepest lookback on, and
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
calls by hand, or write the formula without them. A definition that no
call reaches reads no stream, so it is kept as written, whatever it reads:
`explicit p(x) := o1[t-1] = x. G o2[t-1] = 0` prints
`p(x) := (o1[t-1] = x). always o2[t] = 0.`

`explicit` refuses, with "not rewritten: ...", every shape where it cannot
keep the verdicts: a `{ }` constant that reads back, a statement under `<->`, `^^`, `?:`, a quantifier or
a past operator, two statements in one alternative of a disjunction, and a read
back outside every statement but beside one. Over finite traces it refuses
only a `{ }` constant that reads back and a statement under a past operator.

A `{ }` constant reads back when the specification it holds reads a stream
before the current step, `x[t-k]` with `k > 0`: in its main formula, in a
definition that formula calls, or in a `{ }` constant inside them. Such a
specification has no older start to write out over infinite traces: its
statements start at step 0, and a read before step 0 that no time constraint
covers is a value of the past, which the program chooses (see [Lookback
initialization](#lookback-initialization)), so `{ o1[t-1] = 0 }:tau != 0` is
`T`. A covered read moves the start
of no other statement: `{ G o1[t] = 0 && G ([t > 0] -> o2[t-1] = 0) && F ([t =
0] && o1[t] = 1) }:tau != 0` is `F`, as it is written as an intersection of
three constants. The index of a recurrence
(`f[n](x) := f[n-1](x)`), a definition in the constant that its formula
never calls, a comment and the text of a constant of another algebra (such
as `{ o1[t-1] = 0 }:nlang`) read no stream, and that text holds no
definition call either (`{ h(0) }:nlang`).

## **Pointwise revision**

As mentioned in the beginning, pointwise revision refers to the feature to incorporate
updates into a currently running specification. To this end, the special output stream `u`
is introduced. A Tau specification written into this stream, will be interpreted as a potential
update. If the proposed update is not realizable as a stand-alone specification, no update is performed. Otherwise,
the pointwise revision procedure is called, updating the currently running specification with the specification
written into `u`.

### Minimal example

Let us work with a concrete, minimal example to make the idea more clear. Afterwards,
the algorithm for pointwise revision is explained in more detail.

Suppose we execute the specification `always u[t] = i1[t]`. By default, both streams are of type `tau`.
This can be done in the REPL by just entering
```
run always u[t] = i1[t]
```
`u[t]` is the special output stream, while `i1[t]` is an ordinary input stream.
Hence, the specification says that the input into `i1` is written into `u` in each step of execution.
We now input `always o1[t] = 1` for `i1[0]`. This will yield the following output,
where the update is printed in its normal form:
```
u[0] := always o1[t]:tau = 1
```
Since `always o1[t] = 1` is a satisfiable specification, the update is accepted and in
the following step 1, the running Tau specification is
```
always (u[t] = i1[t] && o1[t] = 1)
```
If we now input `always (o2[t] = 0 && o2[t] = 1)` for `i1[1]` in the next step,
no update is performed, because `o2[t]` cannot be 0 and 1 at the same time. So this
is an example of a very simple unsatisfiable specification.

Finally, in the next step we input `always o1[t] = 0` for `i1[2]` as a proposed update. This is a satisfiable specification but contradicts
the currently running specification (we required `o1[t] = 1`). The pointwise revision algorithm will replace the
part of the specification that defines `o1` with the update, yielding `always o1[t] = 0`,
in order to ensure that the new specification is satisfiable. The part `u[t] = i1[t]` shares
no output with the update, so it is kept.

Running this example in REPL (see [The Tau REPL](#the-tau-repl) below) yields:
```
tau> run always u[t] = i1[t]

Temporal normalization of G specification reached fixpoint after 0 steps, yielding the result:
u[t]:tau = i1[t]:tau

Execution step: 0

i1[0] : tau := always o1[t] = 1
u[0] := always o1[t]:tau = 1

Temporal normalization of G specification reached fixpoint after 0 steps, yielding the result:
o1[t]:tau = 1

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

Temporal normalization of G specification reached fixpoint after 0 steps, yielding the result:
o1[t]:tau = 0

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
Note, in order to interpret the output, that `1` of type `tau` is represented as `T` and `0` as `F` (every program, and no program).
Furthermore, Tau specifications are always displayed normalized during execution.
The REPL informs the user whenever an update was done successfully by printing the new, updated specification.
When rules of the running specification give way to the update, the lines after it say at which steps, and
which outputs no rule speaks of there; when none does, nothing more is printed.

An update made of rules leaves an output that it does not name at the value the old rules give it. Where
the old rule reads another output of the same step, that is the value with the old output, not with the new
one. With `always (o1[t]:sbf = i2[t]:sbf && o2[t]:sbf = o1[t]:sbf)` running, the update
`always o1[t]:sbf = 0` leaves `o2` equal to `i2`, and no longer to `o1`. (The line that says which rules hold
at every step names `o2` there: it means `o2[t] = i2[t]`, which is what the old rules together say of `o2`.)
There are two ways to make `o2` follow the new `o1`: say the rule of `o2` again in the update, or turn on the
option `revision-by-rule`. That option goes before `revision-by-rules` and keeps the rule of `o2` as it is
written.

With the option `revision-by-rules` off, and for an update that is not kept as rules (see
[Pointwise revision details](#pointwise-revision-details)), the rules that share outputs give way together,
so an update can leave an output free that it does not name.
With `always (o1[t]:sbf = i2[t]:sbf && ([t > 0] -> o2[t]:sbf = (o2[t-1]:sbf | o1[t]:sbf)))` running,
where `o2` remembers whether `o1` was ever 1, the update `always (i3[t]:sbf = 1 -> o1[t]:sbf = 0)` prints, with
`revision-by-rules` off,
```
Where i3[t] = 1 && i2[t] != 0, the old rules of o1 and o2 give way to the new one: o2 is free there.
```
(or the same condition written otherwise): at such a step `o2` can forget what it remembered. With the option
on, as it is by default, nothing is free there: `o2` becomes 1 at such a step, as if `o1` had been 1. An update
that also says `&& o2[t]:sbf = (o2[t-1]:sbf | o1[t]:sbf)` makes `o2` follow the new `o1`. Write it without
`[t > 0]`, which counts from the first step of the update and would leave that step out.
The condition is left out when it is long, and, with the option `revision-by-rule` off, when the rules it is about
read or give a value of a type such as `bv[n]`, `int[n]` or `f16` (not `qlt` or `str`); the
line then begins with "At a step where they contradict the new rule". With the option
`revision-by-rule` on, the line
also says when nothing settles what an output is where its rule gives way: a counter that is never to be 2
(`always o1[t]:bv[2] != {2}`) needs a rule for what comes after 1, or it goes on from any other value.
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
| `unchanged` | the running specification already implied the update, after every past; the revision number stays |
| `refused` | the update is not in force, and nothing changed; the reason says why |

An update given twice is `applied` the first time and `unchanged` the second. `unchanged` is
answered only where it was proved: updates with bitvector arithmetic are compared as they are written, so
one that adds nothing can still be `applied`. The reasons of a refusal are:

| reason | the update | example |
|---|---|---|
| `unsat` | holds in no trace | `always (o2[t] = 0 && o2[t] = 1)` |
| `restricts-inputs` | has a statement about inputs alone, which no program chooses | `always i7[t]:sbf = 0` |
| `unrealizable` | holds in some trace, but no choice of the outputs keeps it for every input | `always o5[t]:sbf = i7[t+1]:sbf` |
| `type` | gives a stream or a constant of the run another type | `always o1[t]:sbf = 1`, where `o1` is of type `tau` |
| `open-time` | reads a time `t` outside every temporal operator | `o1[t] = 1` |
| `free-variable` | has a free variable | `always o1[t] = x` |
| `history` | reads a step the run does not have | `o1[-9] = 1` at step 3, or `always o5[t]:sbf = i7[t-1]:sbf` with a new `i7` |
| `constant` | has a `{ }` block that reads a constant the update itself brings | |
| `not-taken` | could be kept, but the specification gave `u` the value 0 | a rule on `i0` at a step with `i1[t] = 0`, in a run of `always (i1[t]:sbf = 0 ? u[t] = 0 : u[t] = i0[t])` |
| `parse` | is no formula | `always o1[t] = (` |
| `failed` | was not decided; the report has the error | |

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

A rule on an input stream that `u` reads is an update given at that step, also when `u` is then 0. The
type of a rule on an input is checked when the step reads it: a conflict is an error of that step, which is
not taken, and the run goes on with the next value. A row of a file cannot be given again: there a rule that
is no formula, or conflicts, ends the run with the error (see [Streams](#streams)).

No other update ends a run, whoever wrote it: one that is not decided, that takes too long or that
Tau cannot compile is `failed`, its errors are printed as warnings, and the run goes on under its rules. Set
`update-time-limit` where others can send updates, to the seconds one may take: without a limit, an update that
is hard to decide holds the run up. Under a `time-limit` or a `memory-limit` an update gets at most half
of what is left of it, so that the run can go on after it.
The one exception is an update that was accepted and names an output whose file cannot be opened (above).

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
type a revision the same way. An uninterpreted constant of the run keeps its type too
(see [Variables and uninterpreted constants](#variables-and-uninterpreted-constants)).

An update is a specification, so its time `t` must stand under a temporal operator as well. The input
`o1[t] = 1` for `i1[0]` is refused as too open, with the error the API's `update` gives, and no update is
performed; the run goes on under its specification. Write `always o1[t] = 1` instead.

The streams of a constant of type tau are the same streams too, at any depth of nested constants and
in the leaves of `-`, `&&&` and `|||`. Before any of its constants is read, a command or a specification
is typed once together with the bodies of all its constants, so that a stream has one type in all of
them. A type the session gives a stream binds, as in any command, also a declaration earlier on the same
line: the text of the command (its formula or any constant, at any depth) types only the streams the
session leaves untyped, and a stream nothing types is of type `tau`. Each constant is then read once,
with those types. Each command of an input line is typed so against the session as the commands before
it left it. The types that inference finds last for the rest of the line: a question on one line does not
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
and asked for again. A value read on its own, as an input, keeps the types its text gives the run's streams, and
one that annotates a stream of the run with another type is refused by the run with
`o1:tau in the input, o1:sbf in the run`. A stream reached only through a call of a definition, not
written in the constant, is not seen by this typing.

### The *this* input stream

Aside from `u` there is another special stream which can be utilized in specifications incorporating updates.
The special stream is called `this` and behaves in the same way as an input stream. However, the input is
not asked from the user. Instead, the currently running specification is written into the `this` stream at each
point in time. For example the following specification always prints the currently running specification
using the output stream `o1`: `always (u[t] = i1[t] && o1[t] = this[t])`.
In a run whose strategy comes from the data game, it is the specification that strategy plays.

The values the run has played are put into `this[t]`: a stream at a fixed step before `t`, and an
input of step `t`, is replaced by the value the run played there. This happens at every step, so
`this[t]` does not depend on whether an update took effect in between. With
`o1[0]:bv[1] = 1 && G(o3[t] = this[t])`, `this[0]` still holds the constraint on `o1[0]`, which
step 0 has to meet, and from step 1 on it does not: the run played `o1[0]` as 1, which makes the
constraint `T`.

### Pointwise revision details

The following is a detailed explanation of the pointwise revision algorithm. Pointwise revision is performed
at the end of an execution step in which a Tau specification, let's call it `update`, is written
into the output stream `u`. First, it is checked that `update` is realizable: whatever the inputs are,
there are outputs at every step that keep it. If there are none, no update is applied.

**What is played after updates.** Take a step with its inputs and its past, and the outputs that the
statements tie together. The first specification allows some answers for them. Each update leaves
those that it allows too, or, where there are none, all that it allows itself. Where this leaves a
choice, the run prefers the answer that keeps the older rules, the newer of them first.

| the specification and the updates | what is played |
|---|---|
| `always` statements that leave every later step an answer, whatever was played before | exactly this, but for the case below |
| `always` statements that can lead to a step without an answer | this among the answers after which the run can go on; the update looks ahead, which can take long |
| goals, such as `F` | the goals of the update are met, and older goals stay, one at a time in the order written, when they can still be met; the `always` statements are revised as above. This says nothing about how much of the old is kept, and may change |
| outputs of type `tau`, statements about inputs alone, the option `revision-by-rules` off | mostly this: a statement that still fits can be lost, and the older of two can win. Outputs of a rule that gives way are all free, those the update does not name included |

The first row has one exception. What an update says again counts as new when it is said in the
same words. In other words it does not. Where a later update ties outputs that had nothing to do
with each other, an older statement can then win over it.

A rule can read an earlier step of an output that has a choice. Then the run looks for a program
that keeps the update and every rule for good, and plays it if there is one. With `o4[t]:bv[2] = 3`
running, take the updates `o1[t] != 0`, then `o4[t] = o1[t-1]`: the program with `o1 = 3` keeps
all three. The update `o1[t] != 3 && o1[t] != 2` ends that. Every rule is revised by itself from
there on: `o1` is 1, since `o1[t] != 0` still fits, and so is `o4` one step later.

The following steps are performed:

1) `update` can refer to the steps the run played by using negative numbers in a stream index,
for example `o1[-k]`. Let `t` be the step the update takes effect at, the one after the step that
writes it to `u`. Then `o1[-k]` is replaced with the value of `o1` at step `t-k`: `o1[-1]` is the
value of the step that wrote the update. The run keeps the values of its last
`revision-history-steps` steps (32 by default, see [REPL options](#repl-options)), so `k` may
reach past the lookback of the specification up to that many steps. When the run has no value of
`o1` at step `t-k`, `t-k` is below 0, or `t-k` is older than the steps the run keeps, no update
is performed. A time constraint of `update` counts from the same step:
its step 0 is the step `update` takes effect at. Written to `u` at step 1, an update takes effect at
step 2, and its `[t > 3]` holds from step 6 on. The revised specification reads every time constraint
on the clock of the run, which starts at step 0, so it states that one as `[t > 5]`; the time
constraints of the running specification keep their steps. The safety plan and the data game read
them alike. After replacing all such streams with
the respective value, it is checked again if `update` is satisfiable given these memory references.
If it is unsatisfiable, no update is performed. Otherwise, we move to the next step:
2) The running specification is stored as **parts**: the clauses that share an output stream
form one part, as the text writes them: `o8[t] = i2[t] && o1[t] = i2[t]` is two parts, although
the two outputs are equal, and an update of `o1` leaves the rule of `o8`. So is `o8[t] = i2[t]`
beside `i2[t] != 0 -> o1[t] = 1`. A condition on the step alone around several rules, as in
`[t > 0] -> (o8[t] = i2[t] && o1[t] = i2[t])`, counts as written before each of them. The rules
in a branch of `[t = 0] ? ... : ...` stay one part: write one `? :` for each output instead. Only the parts
that share an output with `update` are revised; the others, among them the definition of `u`, are kept
unchanged. The clauses of
`update` that share no output are revisions of their own: `o7[t] = 1 && o8[t] = o5[t-1]` revises the
rule of `o7` and leaves that of `o5` in force. Parts that share an output with one such group of
clauses are merged first.

   **Rules that give outputs their values** need no alternatives. A rule is `condition -> output =
   term`, where the condition and the term read inputs, earlier steps and time constraints, however it
   is written: `G (i2[t] = 1 -> o1[t] = i3[t])`, `G (i2[t] != 1 || o1[t] = i3[t])` and two outputs in
   one clause, `G (i2[t] = 1 -> (o1[t] = 0 && o2[t] = 1))`, which is a rule for each. When `update` is
   made of such rules and so are the parts it shares an output with, each output is a part of its own
   that keeps its rules in order. At a step the newest rule whose condition holds gives the output its
   value, and where the condition of none holds the output is free. With `o1 = 0` running, the updates
   `i2 = 1 -> o1 = 1`, `i2 = 2 -> o1 = 2` and `i2 = 1 -> o1 = 3` play 3 where `i2` is 1, 2 where it is 2
   and 0 elsewhere. An update of `o1` leaves the rules of every other output, those of the same clause
   and those that read earlier values of `o1` included. The revised specification writes each rule once.
   A rule about steps that are over leaves it with the next update of its output, and so do all the
   older rules once the rules of one update give the output a value at every step.

   **Updates that leave an output a choice**, such as `o1[t] != 0` or `o1[t] = i1[t] || o4[t] = 0`, are kept
   in order in the same way, also where they read earlier steps. At a step the newest holds, and each
   older one, from the newest on, is kept where it can hold with those kept before it; where it
   cannot, as few outputs as possible differ from what it allowed.
   With `o1[t] & o4[t] = 0` running, `o4 = 1` leaves `o1 = 0, o4 = 1`, and `o1 = 1` after it plays
   `o1 = 1, o4 = 1`: `o4`, of which the last update does not speak, stays. An output stays also where the
   rule that gave it its value is about both: with `o1` and `o2` never 1 together running, and `o1 = 1` where
   both `i1` and `i2` ask, the update "where both ask, `o2 = 1`" leaves `o1 = 1`, so both are 1 there. Say in the
   update again that they are never 1 together, or keep updates from breaking it in the rule of `u`.

   A rule or a choice that fits what came after it at a step is played at that step, also when it
   cannot fit at every later one: with `o1[0]:bv[3] = 0` and `o1[t] = o1[t-1] + 1` running, the update
   `o1[t] != 5` plays 0, 1, 2, 3, 4, and gives the counting up at the one step where it would be 5. The
   next step counts on from the value played there. The revised specification is
   printed as definitions, one or two for each update, that speak of each other and read back:

   ```
   r1(o1:bv[2]) := (o1 != 0). r2(o1:bv[2]) := r1(o1) && ((o1 = i2[t]) || !(ex y1:bv[2] (r1(y1) && (y1 = i2[t])))). always r2(o1[t]:bv[2])
   ```

   `r1` is the newest. `r2` says: what `r1` asks, and `o1 = i2[t]` unless nothing meets both. Where the
   specification reads an earlier step, each value read is an argument: `r1(o1:bv[2], p1:bv[2]) := (o1 = p1)`
   is called as `r1(o1[t]:bv[2], i2[t-1]:bv[2])`. There a definition with a time constraint is printed, but
   refused as input (see [Lookback initialization](#lookback-initialization)). An update that gives every output of
   the choice its value at every step ends it.

   A statement about fixed steps, such as `o1[2] = 3` or `o1[2] = i1[1]`, is a rule for that step:
   `o1` is 3 there, and what ran before gives the other steps their values.

   The steps below revise everything else: an update or a part that has `F` statements, asks something
   of the inputs alone, names an uninterpreted constant, or has streams of type `tau`;
   and an update after which a program can keep every rule at every step by what it chooses at an
   earlier one, since that program is the one to run. The option `revision-by-rules` turns all
   of this off.
3) A part is an ordered list of **alternatives**, strongest first. At each execution step the
first alternative that has a solution for the current inputs and memory is executed. Where a rule
reads an earlier step of an output, and the part has no `F` statement, this is the first alternative that also keeps what the
newest statements ask, the older ones as far as they fit beside them. What an update needs to go on counts as
a part of it: a step does not keep an old rule where the update by itself would then have no answer at the
next one. With `o5[t] = i2[t]` running, the update `o7[t] = o5[t-1] && (o7[t] = 0 || i2[t] = 0)` needs `o5 = 0`,
since `o5 = 1` would break it at the next step, so `o5` is 0 also where `i2` is 1. What only two statements
together would need takes no step from an old rule. After `o7[t] = o5[t-1]` and then `o7[t] = 0` each of the two
can go on whatever `o5` is, so `o5[t] = i2[t]` stays, and where `o5` was 1 the older of the two gives way. When Tau cannot
decide whether an alternative has a solution, the step stops with the reason instead of executing a
weaker alternative. Let `aw_update`
denote the `G` part of `update`, what it says about fixed steps and constants included, and, for each
alternative `A_i` of a part, let `b_i` denote its `G` body.
The clauses of `update` are tried in order, and the first one that yields a revision is taken.
Clauses that differ only in what they say about fixed steps are one clause: `(o1[4] = 0 && F A) || (o1[4] = 1 && F A)`
leaves `o1[4]` open, and a running rule that asks `o1[4] = 1` stays.
The operands of a union have no order: one that holds together with the running specification is taken
before one that makes a part of it give way. (Not yet so for a union that the specification itself writes
out in constants, as `u[t] = {A}:tau | {B}:tau`: there the first operand that yields a revision is taken.) When the
operand chosen has no program from the values already played, the other operands are asked before
anything weaker.
   - If the clause is not satisfiable from the current step on, the next clause is tried.
   - If each step of the alternatives from the step `update` takes effect at meets the clause,
     whatever was played before, the part stays unchanged. An implication between the formulas is
     not enough: the part may play another alternative at each step, the steps before may have been
     played under another specification, a rule that looks back starts later than a clause of
     `update`, which does not wait, and a run can end where the formulas speak of endless ones. So
     with `G o1 = 0` running since the last step, `G (o1[t-2] = 0 || o2[t] = 1)` is not implied: two
     steps ago `o1` may have been 1. Nor is an `F` statement that only the first steps of the run
     met. A clause that is implied and not seen to be is conjoined like any other: the part is longer
     and means the same.
     A past counts also when this run has not reached it: with `o1[t]:sbf = 1` running,
     `o1[t]:sbf = o1[t-1]:sbf` is no repetition, since after a step with `o1 = 0` it asks for 0. It is
     the newer rule from then on, so an update that sets `o1` to 0 for one step leaves it at 0.
     Where a later update can take the outputs to a step at which no alternative has a solution and the
     clause has one, an implied clause is added as the last alternative: with `o1 = 0 && o1[t] = o1[t-1]`
     in force and `o1[t] = o1[t-1]` sent again, a later `o1 = 1` for one step leaves `o1 = 1`.
   - Each body becomes `b_i && aw_update`. Where `aw_update` names steps, by a fixed position or a
     time constraint, `b_i` is asked at every step where it holds with `aw_update` and at no other:
     with `always o1[t]:bv[1] = 1` running, the update `o1[0]:bv[1] = 0` written at step 0 plays `o1[1] = 0`
     and `o1 = 1` again from step 2 on. A rule that reads the step before goes on from the value the
     update sets: with `always ([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2] + {1}:bv[2])` running and
     `o1[1] = 2`, take the update `always ([t = 2] -> o1[t]:bv[2] = {3}:bv[2])`, written at step 1. Its
     step 2 is step 4 of the run. From step 2 on the run plays 3, 0, 3, 0, 1: only step 4 breaks the rule.
     Where a program from the values played keeps `b_i` at every step,
     the named ones included, `b_i` gives way at none: with
     `always ([t > 0] -> o2[t]:bv[2] = o1[t-1]:bv[2])` running, the update `o2[2]:bv[2] = {1}:bv[2]` plays `o1 = 1` at the step before the one it names.
   - An alternative whose new body is `F` is dropped. One that no input sequence lets hold at every
     step is dropped when it carries `F` statements, or when the update alone asks as much wherever
     the two have a solution. Otherwise it is played at the steps where it has one: with
     `always o1[t]:bv[1] = i1[t-1]:bv[1]` and the update `always o1[t] = 1` in force, the update
     `always (i1[t] != 0 -> o1[t] = 0)` leaves `o1 = 1` wherever `i1[t]` is 0, also after a step where
     `i1` was 1, although the three can hold together at no two steps in a row. With
     `always o1[t]:bv[1] = 1` running, the update `always (o1[t-1]:bv[1] = 1 -> o1[t]:bv[1] = 0)` plays 0 after a 1
     and 1 after a 0.
   - Each alternative is played through its executable form, which answers every input from every
     step it reaches. An alternative that holds only for some input sequences has none; it is played
     at the steps where it has a solution that also keeps one of the executable alternatives after
     it able to answer every input, so a step it plays never leaves the part without a solvable
     alternative. When it and the executable alternatives after it read their own step only, a
     step leaves nothing the next one reads: it is played with every solution it has at the step,
     not only those an alternative after it allows (with the updates `o1 = 0 || o1 = 2` and
     `o1 != 0` of the example below, the second leaves `{1,2,3}`, not `{2}`). Such an
     alternative with `F` statements (the `F` parts of `update` that each alternative and each
     guard below carries) is played the same way, by its `G` body, when every executable
     alternative after it has each of its `F` statements, which they pursue; otherwise it is
     dropped. With `o1[t]:bv[2] = i3[t]:bv[2]` running, the update `(always o1 != 3) &&
     (sometimes o1 != 0)` plays `o1 = i3` wherever `i3 != 3`. A middle
     alternative (neither the first nor the last) made only of `always`
     statements is played the same way, by its body, when its executable form would add flag
     streams for its time constraints, which the other alternatives of the part could read under
     the same names, or when the check of its executable form gives up.
   - If `G` of the disjunction of the new bodies, together with the `F` parts of `update`, is not
     satisfiable, or a later update can take the outputs to a step at which they have no solution and
     `aw_update` has one, `update` itself is appended as the last alternative. If in that case `update`
     has no `G` part, it replaces the whole part instead.
   - Each alternative keeps its own `F` statements when they remain satisfiable with it.
   - After the alternatives revised from an alternative `A_i` comes the guard `update` where
     `A_i` has a solution at the step (`aw_update && ex [outputs of the step] b_i`): where `A_i`
     is the alternative the part plays but `b_i && aw_update` has no solution, the update alone
     is played, never an alternative after `A_i` with the update. This makes updates in a row
     the operator below applied to the running specification each time: with `o1[t]:bv[2] =
     i3[t]:bv[2]` running and `i3 = 0`, the updates `o1 = 0 || o1 = 2`, `o1 != 0`, `o1 != 2`
     and `o1 != 3` leave `{0}`, `{1,2,3}`, `{1,3}` and `{1}` for `o1`.
   - Duplicate alternatives are removed, and so is an alternative no step reaches: a guard
     after the last conjunction with the update when the update alone is last, every
     alternative after a guard that is the update alone, and, when every alternative reads its
     own step only, an alternative whose `ex [outputs]` implies that of an earlier one, and one
     that the next alternative contains and does not go beyond where it has a solution. So a rule
     that says what an output is for every input takes the place of the rule before it, and the
     specification does not grow when a rule is replaced many times. Every
     other alternative is kept: no option drops a preference tier, since a run without it
     plays another program.

Taking the alternatives in order realizes the pointwise revision operator
`update && ( (ex [outputs] aw_update && aw_spec) -> aw_spec)` at every step, where `aw_spec` is the
`G` part of the running specification (the alternative the part plays at the step) and `[outputs]`
are the output streams of the step:
at a step where the current input lets `update` and the old specification hold together, both are
executed, and otherwise only `update` is. The name _pointwise revision_ originates from this behavior.
The guard formula itself is never built.

With the option `revision-by-rule` on (off by default), a part with one alternative that defines its
outputs one after the other is revised rule by rule instead. An output's rule is the conjuncts that
say what it is given the outputs before it; the last output of the order is one whose conjuncts have
a solution for it whatever the others are, and the outputs before it are found the same way. In
`always (o1[t] = i1[t] && ([t > 0] -> o2[t] = (o2[t-1] | o1[t])))`, `o2` is defined from `o1` and not
the other way round. Each conjunct of `aw_update` speaks of the last output it reads, `x` say, and the
rule `D` of `x` becomes `B && ((ex x. B && D) -> D)`, with `B` the conjuncts that speak of it. The
rules of the other outputs stay as they are: they read the new value of `x`, and always have a
solution. So `always (i2[t] = 1 -> o1[t] = 0)` changes `o1`, and `o2` goes on from what it remembers
and the new `o1`. Where a rule in conflict reads an output that is itself left several values, `update`
with the whole part is tried first at the step, as without the option. The parts that are not
written so (a relation such as `o1[t] < o2[t]`, which has no solution for either output at some values
of the other, a condition on inputs alone, a goal), and the updates that bind an output through another one or have a goal, are
revised as above. An update about one step, such as `o1[0] = 0` ("not tomorrow"), is a rule of that step: the same as
`always ([t = 0] -> o1[t] = 0)`. This depends on how the specification is written, not only
on its programs: with the rule of `o1` put in the place of `o1` in the rule of `o2`, `o2` no longer
follows `o1`. The rules are read as they were written, with definitions applied, and a part whose
written rules are not shown to say what it plays is revised as above.

A part that the revision leaves as it was keeps playing as it did, and its `F` statements keep
counting from the step they did. This is not so when `update` issues again an `F` statement the part
still waits for, and its body reads an earlier step (`o1[t-1]`), reads a fixed step not yet played,
or nests a temporal operator: issued at a later step, such a statement is another obligation. The
part is then rebuilt from the step `update` takes effect at, and the statement counts from there, so
one witness from that step on meets both.

When `U`, `R`, `W`, `S` or `T` occurs in the running specification or in `update`, each alternative is
revised by a temporal procedure instead. Its `always` clauses with a step formula as body are one body
`b`, and so are those of `update` (`u`): that part is revised by the operator itself,
`always (u && ((ex [outputs] b && u) -> b))`. The other clauses of the running specification that are
satisfiable together with `update` are kept, and the others are revised operator by operator against the
clause of `update` with the same temporal operator (the invariant side is revised pointwise, and the commitment of
the running specification is kept when it stays satisfiable). An `always` clause against an update clause that
reads fixed steps only, such as `o1[0] = 0`, is kept at every other step and is free at the steps the update reads,
when the result stays satisfiable. If the result is not satisfiable,
the clauses join `update` one at a time, the ones `update` admits as they are first, and each one is
kept only when the result stays satisfiable; with none kept, `update` alone is taken.

Without rules, that is with the option `revision-by-rules` off and for what the rules above do not
cover, the pointwise procedure has a known limit: it keeps or drops the `G` body of an alternative whole.
A body that is `F` with `update` is dropped as one, even when only some of its conjuncts conflict,
and the conjuncts that `update` admits go with it. With that option off, in `run always (u[t] = i1[t] && o1[t]:bv[1] =
i2[t]:bv[1] && o2[t]:bv[1] = o1[t]:bv[1])`, the update `always o1[t]:bv[1] = 0` leaves `o2` free at
every step with `i2[t] = 1`: `o1` and `o2` form one part, its body has no solution with the update
there, and the update alone is played, so `o2[t] = o1[t]` is not asked at that step although the
update admits it. (With the option on, `o2` keeps the value of `i2[t]`.) Keeping the conjuncts of a body that the update admits is
not done yet: the operator keeps the running body at a step exactly where it has a solution
with the update, and drops it whole elsewhere. The temporal procedure does the same with the
`always` clauses (it joins them into one body), and splits the invariant sides of `U`, `W`, `S`
(left) and `R`, `T` (right) at their top-level conjunctions, so it keeps or revises each of those
conjuncts on its own. The commitment side of a running clause that `update` meets with the same
`U`, `W`, `S`, `R` or `T` operator is not split: it is kept whole when it stays satisfiable, and
otherwise replaced by that of `update`.

An update written at step `s` holds at every step from `s+1` on, and no clause of it waits: a clause
that looks back reads at `s+1` the values the run played before the update. For example, updating a
specification in step `s` with `always o1[t] = i1[t-1]` means that `o1[s+1]` is `i1[s]`, and
`always o1[t]:bv[2] != o1[t-1]:bv[2]` asks `o1[s+1] != o1[s]`. The same holds for the running
specification: where it holds together with the update, each clause of it is asked at every step from
`s+1` on, one that looks back included. `t = 0` in the update is step `s+1`, so
`always ([t > 0] -> o1[t]:bv[2] != o1[t-1]:bv[2])` leaves `o1[s+1]` free. An update that starts a
sequence of its own needs that guard, as a specification does:
`always (([t > 0] -> o1[t]:bv[4] = o1[t-1]:bv[4] + {1}) && o1[0]:bv[4] = {5})` counts from
`o1[s+1] = {5}`, while without the guard it also asks `o1[s+1] = o1[s] + {1}`, and is refused unless
`o1[s] = {4}`.
A specification, unlike an update, cannot read a stream at a
fixed position before step 0: `sat`, `run` and the other formula commands refuse `o1[-1]`
with "the stream position o1[-1]:tau is before step 0, which no run plays".
Such a read stays in the text of a `:tau` constant, as in an update. A `:tau`
constant is the set of programs that realize it, the inputs universal and the past before
step 0 chosen by the program; it is 0 when that set is empty. So when such a constant is decided, whether it is 0 or equal to another, each
stream it reads before step 0, by a fixed step or by `x[t-k]` at a step before `k`, an input as well as an output, is one value
the system chooses before the play: the constant is not 0 when some choice of those values
lets the system win: `{ always (o2[t]:bv[1] = 1 && i1[-1]:bv[1] = 1) }:tau` is not 0. Beside an
uninterpreted constant, the constant is not 0 at the values of it for which some such choice
wins, whether each value is decided alone or the data game gives the condition on them at once
(`{ always (i1[t]:sbf & <:c>:sbf = o2[-1]:sbf) }:tau` is 0 exactly when `<:c>:sbf != 0`). So two update
values are equal exactly when they agree for every choice of the values before step 0: the
value of a constant does not change when an update puts it at a step whose history is any
of them. A past operator (`O`, `H`, `S`, `T`) is the exception: in a value it starts at step 0, and
in an update it reads the steps the run played before it (below), so
`{ always O (o1[t]:bv[1] = 1) }:tau` and `{ o1[0]:bv[1] = 1 }:tau` are equal, and after
`o1[0] = 1` only the second one asks for 1 again. The safety pipeline and the game read these values alike. A decision on the
constant itself, `realizable { always o2[t] = 1 && i1[-1] = 1 }:tau`, asks about its set of
programs, as for every term of type tau (see
[Program-level combination of specifications](#program-level-combination-of-specifications)).
A specification with semantic operators is anchored at step 0 and refuses a fixed step before it as any specification does
(see [Lookback initialization](#lookback-initialization)).

An update is therefore accepted only when it has a program from the values the run played. With
`o1[s] = 0`, the update `always (o1[t]:bv[1] = o1[t-1]:bv[1] && o1[t]:bv[1] = 1)` has none: `o1[s+1]`
would have to be `0` and `1`. It is refused, although a run started with it has a program, and so is
`always o1[t-1]:bv[1] = 1`, which asks `o1[s] = 1` at step `s+1`. The same check decides how much of the
running specification the first steps keep: when the running specification and the update go together
from a start of their own but not from the values played, `update` alone follows the alternatives of
the part and plays at the steps where none of them has a solution. With
`o1[t]:bv[1] = o1[t-1]:bv[1]` running and `o1[s] = 0`, the update `always o1[t]:bv[1] = 1` gives
`o1[s+1] = 1`, where the running clause has no solution with it, and both hold from step `s+2` on.

An update is a value of type `tau`, so it can be made of several. With
`run always u[t] = i1[t] & i2[t]` two people say what is to hold, and the update is what both say:
`{ A }:tau & { B }:tau` is the update `A && B`, each statement as if it came alone, whatever the
other looks back to. When the two contradict each other the value is 0, and there is no update.
The operands of a union, a complement or a symmetric difference read the steps before the update
in the same way: `{ always o2[t]:bv[1] = o2[t-1]:bv[1] }:tau | { always o3[t]:bv[1] = 1 }:tau` either
keeps the value `o2` has when the update comes, or sets `o3`. With `u[t] = i1[t] | i2[t]` and two
rules that both ask `o1[t] = o1[t-1]`, the update keeps `o1` from the step played last on.

What a step before the update reads:
- a value the run played, while the run still keeps the step (see `revision-history-steps`). An
  update that can depend on a step no longer kept is refused, for `o1[-40]` as for `o1[t-40]`, and
  the warning names the step. A guard starts the clause where the steps are kept: with 32 steps
  kept, `always ([t > 7] -> o3[t]:bv[1] = o1[t-40]:bv[1])`. Or let the run keep as many steps as
  the update looks back, before the steps are played: `set revision-history-steps 40`, or 0 for all. Not yet so
  for an update that holds only rules whose time constraint ends below their lookback:
  `always ([t = 1] -> o2[t]:bv[1] = o3[t-2]:bv[1])` alone performs no update, without a message. Write
  `[t >= 1]`, or the steps themselves: `o2[1]:bv[1] = o3[-1]:bv[1]`;
- a step before step 0 does not exist, nor does a step before the update of a stream the run did not
  have, input or output, nor one before an earlier update brought the stream, nor one the run no
  longer keeps. An update that can depend on a comparison that reads one is refused, as a
  specification is (see [Lookback initialization](#lookback-initialization); not yet so for some
  reads in past operators, see the end of this section). So the update
  `always o5[t]:bv[1] = i5[t-1]:bv[1]` with a new `i5` is refused, also written with `!=` or beside
  an alternative (`always (o5[t]:bv[1] = 1 || i5[t-1]:bv[1] = 0)`), and so is
  `always o1[t]:bv[1] = o2[t-2]:bv[1]` written at step 0, which reads `o2[-1]` at step 1. A
  time constraint starts the clause where its reads exist:
  `always ([t > 0] -> o5[t]:bv[1] = i5[t-1]:bv[1])` leaves `o5[s+1]` free, and `o5[s+2]` is `i5[s+1]`.
  The starred read makes the comparison true there instead (and `!=`, its negation, false):
  `always o5[t]:bv[1] = i5[t-1*]:bv[1]` is that same update when `i5` is new, and reads `i5[s]` at step
  `s+1` when the run has it. So does a starred fixed step, `o1[-3*]`. The value is read with the
  steps the run has when it is read, so a starred lookback is refused in a value that `u` takes at a
  later step (`u[t] = i1[t-1]`), and in a union, a complement or a symmetric difference of `{ }`
  constants, as in every `{ }` constant;
- a read ahead relates steps of the update alone: `always o5[t+1]:bv[1] = i5[t]:bv[1]` leaves `o5[s+1]`
  free, whether the run has `i5` or not, and `(o1[t+1]:bv[1] = 1) U (o2[t]:bv[1] = 1)` takes no `o2 = 1`
  played before the update as its witness. A past operator reads the steps the run played, also beside
  a read ahead: `G((o2[t+1]:bv[1] = 1) <-> O(i2[t]:bv[1] = 1))` counts an `i2 = 1` before the update.
  An update whose past operator depends on a step without a value is refused too (below, "Past
  operators in an update");
- an input at a step the run did not read it, and a step older than those the run keeps, have no
  value. Which value a condition has there is not said, but equal conditions have equal ones: over
  one bit, `i2[t-1] != 1` and `i2[t-1] = 0` give the same run. An update that names a step
  the run no longer keeps by a fixed position (`o9[-40]`) is refused, and the message
  names the step. So is one that can depend on such a step through a lookback, but for a value the
  running specification itself still looks back to: with the 32 steps a run keeps by default,
  `always o3[t]:bv[1] = o9[t-40]:bv[1]` is refused, and
  `always ([t >= 8] -> o3[t]:bv[1] = o9[t-40]:bv[1])`, which leaves `o3` free at its first 8 steps, is
  not. Or let the run keep at least as many steps as the update looks back, before the steps are played:
  `set revision-history-steps 40`, or 0 for every step.

Each alternative of a part the revision builds is asked at the first steps with its clauses at each
step up to the end of its deepest lookback, together with its executable form at that step, so
a value chosen at `s+1` leaves the next steps a solution. An alternative that holds only for some
inputs is played where it has a solution at the step, as at every later step. With
`o1[t]:bv[2] = i3[t]:bv[2]` running and the update `always o1[t]:bv[2] != o1[t-2]:bv[2]` written at
step `s`, step `s+1` plays `o1 = i3` unless `i3[s+1] = o1[s-1]`, and every step after it plays the
same way.

A part the revision keeps plays on as if there had been no update: its clauses, its time constraints
and its goals read the clock and the values of the run as before. An update that every part it
touches already implies after every past, and that adds no part, leaves the specification as it is, so
`[t > 0] -> u[t] = this[t]`, which writes the running specification back at every step from step 1 on,
leaves a counter of it counting. (Without the guard, `this[0]` still holds a start such as
`o1[0]:bv[4] = 0`. As an update this is a demand on its own first step, `o1[1] = 0`, and the counter
starts again.) In `run always ([t > 0] -> (u[t] = i1[t] && o1[t]:bv[1] != o1[t-1]:bv[1]))`, an update
`always o4[t]:bv[1] = 1` written to `u` at step 2 asks `o4[3] = 1` and `o1[3] != o1[2]`.
A time constraint of the running specification keeps its step in a part the revision builds as well:
in `run always (u[t] = i1[t] && ([t = 10] -> o3[t]:bv[1] = 1))`, an update
`always (o3[t]:bv[1] = 0 || o3[t-1]:bv[1] = 0)` written to `u` at step 8 keeps `o3[10] = 1`, so it
gives `o3[9] = 0`.

A run whose strategy comes from the data game is revised the same way: its game starts from the values
already played (see the data game above).
An update of a safety run about new outputs alone leaves every running rule as it is, also when it reads
steps played before it or has a time constraint.

An update that no clause of a safety run plays, such as a disjunction whose disjunct the
system must pick by the inputs or a temporal operator nested in another, is handed to the
data game: when the game of the revised specification is won, the run plays its strategy
from the revision step on, as a run that started with that specification would. An update
with `U`, `R`, `W`, `S` or `T` (`O` and `H` read as `S`), under `G` or not, always goes to the
data game. When the game refutes every alternative of the revision, it plays `update` itself
with the parts it does not touch.
As the game decides a candidate as a whole, it does not take the alternatives of the revision
step by step: after the conjunction of the running part with the update (played when its game is
won, a program of the revision), it plays the revision as one formula, the operator above,
`always (u && ((ex [outputs] b && u) -> b))` with the goals of `update` (first with the running
goals), `b` and `u` the `always` bodies of the revised part and of the update; only when that game
is refuted does the update alone follow, with a warning that the revision is unrealizable. The
operator is built for every clause of `update` the revision is made by, the later ones the game
reaches when it refutes every candidate of the earlier ones included, whenever both `always` bodies
are step formulas (no temporal operator inside them). Where the running part holds a choice between
statements, as an earlier union leaves one, the operator keeps the choice as it is, then takes `b` with
one side of it after the other, and last gives the choice up. An operator that cannot be built (its
normalization fails) is no candidate: the report says why, and the other candidates are still
decided. Nor is it refuted, so the revision is undecided: the update alone, which drops the running
part at every step, is not played (neither last nor as the revision where the update has no solution
with the running part), no later clause of `update` is tried, and with no candidate won
the run says that the updated specification could not be decided. The guards of a revision played step by step
(see the revision details above) are no candidates here: decided as a whole, "the update where the
running part has a solution" is the update alone, or one the inputs must keep, and played before
the operator it would drop the running part at every step. After
`G(o2[t]:bv[1] = 1)` and an update `always ((i3[t]:bv[1] = 1 -> o2[t]:bv[1] = 0) && o6[t]:bv[1] = 1)`
on a run of the data game, `o2` is 1 at every step with `i3 = 0`.
For LTL revisions the game tries a weaker alternative only after refuting
the stronger one. If it cannot decide, the run stops and reports why.

A specification starts at step 0, and an update holds from the step it takes effect at. A
past operator in `update` (`O`, `H`, `S`, `T`) reads the steps the run played before that
step, as a lookback such as `i1[t-1]` does, and a past operator of the running specification
reads the steps since that specification started. The revision of the data game reads those
steps into the formula: after `i2[0] = 1`, the update `G((o2[t] = 1) <-> O(i2[t] = 1))`
written to `u` at step 1 asks `o2 = 1` from step 2 on, and a running clause
`G((o2[t] = 1) || !O(i2[t] = 1))` asks the same once a revision keeps it.

Past operators in an update: a step before step 0 has no value, nor has a step before the update of a stream new to the run, or
an input at a step that did not read it. An update is refused when a past operator of it depends on
a comparison that reads one; the warning names the read, and the run goes on as it was. Written at
step 1, `G((o2[t] = 1) <-> O(i2[t-1] = 1))` reads `i2[-1]` at step 0. After `i2[0] = 1` that read
decides nothing, as `O` holds from step 1 on, and the update is made; after `i2[0] = 0` and
`i2[1] = 0` it decides `o2[2]`, and the update is refused. There are two ways to write it:
- `O([t >= 0] && i2[t-1] = 1)` counts the steps from the update on, as `t = 0` is the step it takes
  effect at. So `O([t >= 0] && i9[t] = 1)` is the way to read a new stream `i9`;
- the star makes a comparison true where its read does not exist, at the steps before the update
  too, and one that is a negation false: `O(i2[t-1*] = 1)` holds from step 0 on, and
  `O(i2[t-1*] != 1)`, like `O(!(i2[t-1*] = 1))`, holds once an `i2` other than 1 was played.

A time constraint reads the clock of its formula: an update's clock counts the step it takes effect at as 0, so
`[t < 1]` in an update that takes effect at step 2 holds at steps 0 to 2 (the revised specification
states it as `[t < 3]`), and a running specification keeps its own clock, so its `[t > 3]` holds from
step 4 on whichever step a revision is made at. The game counts its steps from the revision step and
reads each constraint moved onto its clock. A past operator whose
operand reads the future may be left open by the steps played: after `i2[0] = 1` and `i3 = 0`
at steps 0 and 1, `O((i2[t] = 1) && G(i3[t] = 0))` holds from step 2 on exactly when
`G(i3[t] = 0)` holds at step 2, and the revision is split on that formula, which a later
revision reads at step 2 again. What the revision then decides reads no step before its own
through a past operator, so it is decided and played from that step as a specification is from
step 0, lookbacks or not, with the identities of past operators over future operands that hold
at step 0 (see [Known LTL limitations](#known-ltl-limitations)). The run keeps one value per
stream and step for this, for its last `revision-history-steps` steps only (32 by default), and
carries the value of each past operator of the running specification forward from step to step,
so a revision reads those values whatever steps the run no longer keeps. A past operator of
`update`, or one of the running specification with a future operator in its operands, reads the
steps kept: a step older than those has a value the run does not know. When the steps kept settle
the operator, as `i2[3] = 1` settles `O(i2[t] = 1)` from step 3 on, the revision reads it; when its
value depends on a step no longer kept, as that of `O(i2[t] = 1)` does when only that step had
`i2 = 1`, no update is performed, and the run says which step it read.

The step that writes an update to `u` does not decide it, since whether an update with a past
operator has a program depends on the steps before the one it takes effect at: decided from
step 0, `G((o2[t] = 1) && O(i2[t] = 1))` has none, while after `i2[0] = 1` it asks `o2 = 1`.
After `i2[0] = 1` and `i3[1] = 1`, the update `G((o2[t] = 1) <-> O((i2[t] = 1) && F(i3[t] = 1)))`
written at step 2 asks `o2 = 1` from step 3 on; with `i3 = 0` at steps 0 to 2 instead, `o2` at
step 3 would have to tell whether `i3` is ever 1, and the revision is refused as unsat. So a tau
value with a past operator that a step reads on a stream whose values flow into `u` (it shares
an equation with `u`, directly or through other tau streams) is an update the run carries, and so is one
that asks for something once where a step before can meet it, as `F (o1[t] != o1[t-1])` does,
unless it is 0 or 1 whatever the run played: the step reads it by rewriting alone, with no step decided, so it is 0 or 1 only when rewriting makes
it `F` or `T`, as it makes `x & x'`, and two such values are equal only when their difference
rewrites to `F`. A value that the specification holds itself is not read so yet: with
`i1[t] = 1 -> u[t] = { G((o2[t] = 1) && O(i2[t] = 1)) }:tau` in the program, `u` shows the
update, but it is decided from step 0, has no program there, and is not performed, without a
message. Typed as the value of `i1` in `u[t] = i1[t]` it is performed. Any other tau value is
data and is decided as a specification is, from step 0:
with `G((i1[t]:tau = 0) <-> (o1[t] = 1))` and no `u`, the value `G((o2[t] = 1) && O(i2[t] = 1))`
on `i1` has no program, and `o1 = 1`.

A run whose strategy comes from the data game plays the LTL
reduction of each revised candidate. The candidate's witness outputs are numbered past the
run's own, and like those they are never printed.

## **Reserved symbols**

Tau Language has a set of reserved symbols that cannot be used as identifiers.
In particular, we require that `T` and `F` are reserved for truth values in Tau specifications
(no variable name starts with one of them; a function or a predicate may be named `T`, and a type `T` or `F`)
and `0` and `1` stand for the corresponding Boolean
algebra elements. The names `min` and `max` are reserved for the
builtin bitvector operations (see [Bitvectors](#bitvectors)): a two-argument
call `min(x, y)` or `max(x, y)` always denotes the builtin, never a
user-defined function of the same name, and Tau warns where one is defined. The names of the other builtin
operations on numbers, `neg` and `abs`, and `sqrt`, `floor`, `isnan` and the others of
[Floating point](#floating-point), are not reserved: a function or a predicate you
define with such a name and as many arguments as the call has is what the call
means, as in `neg(x:sbf):sbf := x'`, and the builtin is meant where there is none.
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
`Ok(1) = 0`, where a function `Ok` is defined. In the same way `Ok[t]` is the
stream `Ok` where that is declared, and else the operator `O` over `k[t]`.

Tau keeps some stream names for its own outputs, and `run` and a stream
definition refuse a specification that uses one: names starting with `w_`, `o__ltl_s`, `o__ltl_ms`, `o__ltl_ctr`, `o__zero_`, `_e` or `_f`,
and the name `o__warmup`. `realizable`, `unrealizable`, `unrealizable_core`,
`explain`, `ltl`, `sat`, `unsat`, `valid` and `gen --aiger` refuse it with the
same error, before any verdict. Each reads its input in full and as written: the
main formula and every definition given with it, called or not, before
simplification could fold the name away. A definition entered in the REPL is
refused when it is entered. A name Tau gives its own streams, such as the
`o__warmup` of a warm-up it keeps, is never the user's: the input is checked
once, before Tau adds any.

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
| -B, --preprocessing | master switch for BA-specific preprocessing passes, e.g. bv predicate blasting (disabled by default). Has no effect. |
| -K, --ba-component-factoring | decide tau-algebra constants per support component (enabled by default) |
| -S, --severity     | severity level (trace/debug/info/warning/error); default `info` |
| -I, --indenting    | indent formulas in output                               |
| --print-types      | print the type of every variable and constant that is not `tau`, so that the printed text reads back with the types it has (off by default) |
| -H, --highlighting | syntax highlighting                                     |
| -b, --benchmarks   | print timings and fixpoint lines (enabled by default)   |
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
| -d, --debug        | debug mode (builds with `DEBUG`: devel and debug)      |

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
|     --revision-history-steps  | played steps a run keeps for its revisions; an update that names an older step, or can depend on one it looks back to, performs no update (default 32; 0 = every step) |
| -Z, --pwr-semantic            | DEPRECATED, no effect: the default fast-mode pointwise revision revises (off by default) |
|     --revision-by-rules       | keep updates that look at no later step in order and find at each step what is left of them (on by default) |
| -t, --step-definitional-propagation | propagate the constants a step formula determines before its paths are enumerated, one path instead of 2^k for k guards reading them (on by default) |
| -p, --block-max-splits        | cap per-block Boole-decomposition splits in anti-prenexing (default 0; 0 = unlimited). Has no effect. |
| -r, --block-max-rounds        | cap anti-prenexing quantifier-block driver rounds (default 0; 0 = unlimited). Has no effect. |
| -N, --ba-decision-pins        | decided tau-algebra rows whose key tree is kept alive across the step sweep (default 4096; 0 = none) |
| -Q, --cqe-max-clauses         | cap the DNF clauses complete quantifier elimination may distribute one scope into (default 0; 0 = unlimited). Has no effect. |
| -g, --lgrs-max-vars           | hand a pure-equality bitvector system with more distinct variables than this to the solver instead of squeezing it per width and computing a ground solution algebraically, whose Boole expansion is exponential in them (default 8; 0 = unlimited) |
| -z, --block-squeeze-cap       | skip block squeezing above this operand-set size (default 64; 0 = unlimited). Has no effect. |
| -P, --max-def-passes          | no effect: time-limit and memory-limit bound definition expansion (default 0) |
| -E, --max-enum-steps          | no effect: time-limit and memory-limit bound the enumeration of recurrence relations (default 0) |
| -M, --max-probe-steps         | no effect (default 0) |
| -R, --max-rewrite-rounds      | no effect: time-limit and memory-limit bound rewriting (default 0) |
| -G, --gc-min-size             | tree-node count floor before gc may trigger (default 256)       |
| -W, --gc-growth-factor        | gc triggers when node count grows by this factor since last sweep (default 1.5; <= 0 disables the growth-triggered sweeps) |
| -j, --max-consistency-subsets | no effect: the k-ary consistency subset checks per atom group in LTL(ABA) synthesis are not capped (default 0) |
| -n, --max-cover-products      | no effect: the ABA oracle's mixed-type coverage expansion is not capped (default 0) |
|     --normalize-timeout       | seconds one quantifier elimination may take, whoever asks for it (a normalization, `qelim`, the API); a quantifier a normalization is left with then makes the command answer UNKNOWN, naming the limit (default 0; 0 = no limit) |
| -A, --cache-bound             | bound the synthesis caches and the verdict memos keyed on a start time, FIFO eviction (default 4096; 0 = unbounded) |
|     --time-limit              | seconds a command may take; past them it answers `time limit reached` (default 0 = no limit) |
|     --update-time-limit       | seconds an update of a run may take; one that takes longer is refused, and the run goes on (default 0 = no limit) |
|     --memory-limit            | megabytes a command may add to what tau holds, the programs it starts counted whole; past them it answers `memory limit reached` (default 0 = no limit) |
| -L, --ltl-alg                 | DEPRECATED, to be removed: `auto` is the default routing; `A`, `B` and `D` have no effect (default `auto`) |
| -D, --ltl-refinement-rounds   | no effect: the ABA-oracle refinement of a realizability check is not capped (default 0) |
|     --ltl-self-check-steps    | steps of the run of the program that checks a realizable or satisfiable verdict; a violated clause, a run that stops before them, or a program that cannot be built is an internal error, but for a verdict decided on the parts that share no output, whose whole program run refuses: then the program of each part is run, and the verdict stands with a warning; a formula that looks back as many steps or more is not checked, with a warning (default 0 = no check; the tests run with 64) |
|     --ltl-strategy-max-states | most states of a strategy; above it ltlsynt is asked again with --simplify=bwoa-sat, and a strategy still above it is used, with a warning (default 0; 0 = no bound) |
|     --ltl-max-game-aps        | no effect: the product game it capped is removed (default 30; at most 30, 0 = 30) |
|     --ltl-fixed-step-split-max-bits | over finite traces only: widest bitvector whose later fixed step, compared with step t inside since or trigger, is split into its values; a wider one, and any other type, reads a held copy there, as every fixed step does over infinite traces (default 2; 0 = never split, at most 16) |
|     --ltl-compositional       | decide and run the parts of a conjunction that share no output each for itself (default off) |
|     --overflow-warnings       | warn after a realizability check where a run reaches an operation without an exact value: a division by 0, the least `int[n]` divided by -1, and with bv-widening a subtraction below 0 or a shift that loses bits (default on) |
| -O, --ltl-window-max-paths    | no effect: the strategy paths the multi-step window oracle examines per check are not capped (default 0) |
|     --program-set-max-disjuncts | most intersections a specification with `|||` is decided as, one by one; past it the expression is decided as one specification (default 64; 0 = never split) |
|     --ltl-max-observations    | no effect: the observation props whose impossible joint values the synthesis skeleton assumes away are not capped (default 0) |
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
|     --ltl-safety-route        | how sat decides a safety formula: by the Tau fixpoints, the game deciding what they leave open, or by the game alone: fixpoints or game (default fixpoints) |
|     --ltl-fixpoint-route      | decide and run a temporal formula by the game of its direct fixpoint reduction where it has one, without ltlsynt (default true) |
|     --program-set-route       | how an expression over values of type tau is found empty or not: by one specification with hidden streams, by a game on the runs of its specifications, or by both, a difference being an error: streams, runs or both (default streams) |
|     --ltl-falling-quantity    | end the game of a quantity that only falls or only grows in one step instead of one for each of its values (off by default) |
|     --output-prefer           | soft output preferences of each step, `stream=value` or `stream=prev`, comma separated, first strongest (empty = none) |
|     --compile-max-table-edges | most edges of a Mealy view gen/compile carries as a table instead of solving as the program runs (default 400; 0 = none) |
|     --compile-build-timeout   | no effect: the cmake build of `tau compile` is stopped only by the time or memory limit of the command (default 0) |
|     --bf-dependence-max-nodes | cap the BDD nodes built to tell whether a Boolean function depends on a variable (default 65536; 0 = unlimited) |
|     --log-max-nodes           | most nodes of a formula a debug or trace line prints; a larger one prints as its size (default 10000; 0 = unlimited) |
|     --lean-decide-crosscheck  | re-decide the lean constant tests through the full normalization and report a disagreement |

Beyond these, each Boolean algebra in the configured pack (`-DTAU_BAS=`, see
"Selecting Boolean algebras" above) may declare CLI options of its own,
addressed `--<ba>-<option>` (`--ba-<option>` for the tau algebra), and present when that BA is part of the build. bv, for instance, declares `--bv-blasting` (bv's own
predicate-blasting switch, enabled by default. Has no effect.), `--bv-blastdepth` (cap
blast-block re-entry nesting in anti-prenexing, 0 = unlimited. Has no effect.),
`--bv-case-split` (bitvector case split of quantified variables tested
against constants, enabled by default. Has no effect.), `--bv-case-split-max-tests` (cap
the constants a quantified bitvector variable may be tested against for the
case split, 0 = unlimited. Has no effect.), `--bv-case-split-max-growth` (cap the nodes the
case split may build, as a multiple of the formula it splits; 16 by default,
0 = unlimited. Has no effect.), `--bv-definitional-elimination` (eliminate
existentially quantified bitvector variables that a total definition in
their scope determines, before the case split; on by default. Has no effect.) with its
caps `--bv-defelim-max-clauses`, `--bv-defelim-max-atoms`,
`--bv-defelim-max-subset` and `--bv-defelim-max-rounds` (flattened clauses
per conjunct, guard atoms per propositional check, clause-subset size and
rounds per block; defaults 16, 18, 4 and 256, `0` = unlimited except for
the atoms, where `0` = 30 and a value above 30 is refused. Has no effect.),
`--bv-quantifier-free-decision` (decide a closed bitvector formula whose binders are all of one kind quantifier-free,
on by default), `--bv-blasting-max-nodes` (the BDD nodes one predicate
blasting may build before it declines; 500000 by default, `0` = unlimited. Has no effect.),
`--bv-bitblast-max-width` (the widest bitvector a question may hold to be
decided on the bits of its values instead of by the solver; 16 by default,
`0` leaves every question to the solver; a question with `fex` or `fall` is
tried on the bits at any width), `--bv-bitblast-max-nodes` (the BDD
nodes a question over bitvectors of at most `--bv-bitblast-max-width` bits
may keep in use at once when Tau decides it on the bits of its values, before
the solver takes it instead; 1048576 by default, `0`
leaves every question to the solver), `--bv-bitblast-qf-max-nodes` (the BDD
nodes the quantifier-free matrix of a closed question may keep in use at
once when Tau decides it on the bits of its values, before the solver takes
the matrix; 16384 by default, `0` leaves every matrix to the solver),
`--bv-solve-timeout` (the most seconds
a bitvector question may take, on the bits of its values and in the solver,
which then stops it at the limit; a question stopped there has no answer, so
the command asking it gives none and reports the limit,
`bitvector time limit reached (bv-solve-timeout, N s)`; 0 by default, which
sets no limit), `--bv-widening` (exact, widened bitvector arithmetic
instead of modular wraparound, off by default) and the retired
`--bv-max-width` (no effect: widening computes up to the widest bitvector
type, `bv[65535]`). Each option `--bv-<option>` reads
`TAU_BV_<OPTION>` at start. In a build without bv, `--bv-blasting`,
`--bv-blastdepth`, `--bv-case-split`, `--bv-case-split-max-tests`,
`--bv-case-split-max-growth`,
`--bv-definitional-elimination`, the four `--bv-defelim-max-*` caps,
`--bv-quantifier-free-decision`, `--bv-blasting-max-nodes`,
`--bv-bitblast-max-width`, `--bv-bitblast-max-nodes`,
`--bv-bitblast-qf-max-nodes`, `--bv-solve-timeout`, `--bv-widening` and
`--bv-max-width` are not
recognized options at all. The options of `qlt` and `hsb` are listed in
[Options and the environment](#options-and-the-environment), and those of
`nlang` in [its section](#nlang--natural-language-boolean-algebra-experimental).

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
spec](#generate-and-compile-a-spec-tau-gen-tau-codegen-tau-compile)).  The
program makes the moves `run` makes, because `tau compile` asks the
interpreter what it executes.  When `run` plays the Mealy machine of the data
game's strategy, and the spec has no update stream `u`, the program carries
that machine as a table of at most `--compile-max-table-edges` edges (400 by
default).  A larger table would take the C++ compiler longer than the program
below, which builds the machine when it starts, as `run` does.  Otherwise `run`
solves as it goes: each step through the safety pipeline, and, for a strategy of the
abstraction or of a data game with no such machine, that game or synthesis
when it starts.  The program then executes the embedded spec the same way,
with the same solver, so it needs `ltlsynt` where `run` does.

A table (`build_program_desc`, and `make_table_provider` in
`src/table_step_provider.h`, which plays one in the interpreter) picks each
step's outputs from the edge that step takes. It plays the strategy of the
abstraction only when every claim an edge makes about the outputs can be met
at that step whatever the inputs and the earlier values are, and the parts of
the spec all start at the same step; otherwise a value chosen now could break
the spec later, as `o1[0] = 1` does for
`always (o2[t] = o1[t-1] && o3[t] = o2[t-1] && o3[t-1] = 0)`. Such a strategy
is refined the way `run` refines it: the data game is solved on the same
abstraction, and the table plays the Mealy machine of its strategy.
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
SyFCo, a name is read whole, so `Go` and `grantRead` are signals, and an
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
input leaves incomplete at its end is a syntax error like any other.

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
* `explicit <tau|repl_history>`: prints the specification with the start
  that each of its statements had before every statement started at step 0
  written into it, and refuses one that calls a definition; `explicit_valid` reads
  it as `valid` does (see
  [Reads before step 0](#reads-before-step-0-and-the-explicit-command)).

* `reset`: returns the session to the state it started in. It stops a run in
  progress, clears the history, the definitions, the input/output streams and
  the caches, and frees the memory nothing uses any more. The arithmetic returns
  to `overflow on`. Options keep their values.

* `overflow on|off`: selects the bitvector arithmetic of what follows, until
  the next `overflow` directive: `on` wraps at the declared width (the
  default for now), `off` types widths (see [Typed widths](#typed-widths-overflow-off)).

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
or any characters in double quotes. A period with no space around it is part
of the text (`set ltl-synth-algo lar.old`); one with a space after it ends the
command.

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
with `DEBUG`.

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

* `preprocessing`: Can be on/off. Master switch for the BA-specific
preprocessing passes, for example the predicate blasting of bv (see below).
Off disables them, whatever their own setting. The case split and the
definitional elimination of bv are not among them: `bv-case-split` and
`bv-definitional-elimination` alone switch those. It is off by default.
Has no effect.

* `ba-component-factoring`: Can be on/off. Controls support-component
factoring of the tau-algebra constant tests: a constant whose clauses share no
variables and refer to no absolute time is decided per component, each
decision kept across steps, instead of as a whole. It is on by default.

* `pwr-semantic`: Can be on/off. **Deprecated** and without effect: the
semantic revision it enabled is removed, and the default fast-mode pointwise
revision revises. Setting it on prints a one-time warning. It is off by
default.

* `revision-by-rules`: Can be on/off. An update made of rules that give outputs
their values, over such rules, is kept as rules, the newest that speaks first, and
one that leaves an output a choice is kept as it came, for each step to find what is left of it (see
[Pointwise revision details](#pointwise-revision-details)), so the specification
grows by the text of the update. Off, the alternatives of the revision are written
out for every update. It is on by default.

* `step-definitional-propagation`: Can be on/off. Before the paths of a step
are enumerated, normalizes the step formula once, substitutes every top-level
`o = c` with `c` a constant and repeats until no new constant appears. It
carries the values into the solution. A guard that reads a value the same step
computes then folds instead of forking the enumeration, so a step with `k`
such guards solves one path instead of up to `2^k`. The solution set does not
change. It is on by default.

* `benchmarks`: Can be on/off. Controls printing of timing benchmarks after
each command, and of the lines on the work of the engine ("Temporal
normalization ... reached fixpoint after ...") that a run starts with. It is
on by default.

* `debug`: Can be on/off. Controls debug mode. Only a build with `DEBUG` has
it, and there it is on by default.

* `ltl-alg`: deprecated. `auto` by default. The word is read in any case,
and an empty text is `auto`. `A`, `B` and `D` are accepted, print a
one-time warning and have no effect: the default routing decides.

The other session options are counts. They take a number through
`set <option> <n>`. A number past what a count can hold is refused, never
wrapped. `time-limit` and `memory-limit` store a larger value as their ceiling,
`ltl-fixed-step-split-max-bits` refuses a value above 16,
and `ltl-max-game-aps`, `qlt-t3-cap` and `bv-defelim-max-atoms` one above
30. `0` means unlimited, except where
the entry below says otherwise: `spec-size-warn` reads `0` as off,
`ba-decision-pins` as none, `gc-min-size` as no floor,
`ltl-max-game-aps`, `qlt-t3-cap` and `bv-defelim-max-atoms` as 30,
`ltl-self-check-steps` as no check,
`compile-max-table-edges`
as none, and `bv-max-width` as 65535.
`gc-growth-factor` takes a decimal,
and a value at or below `0` disables the growth-triggered sweeps. Each count
reads its variable `TAU_<NAME>` at start, and `get` shows the stored value,
which is the value in force.
The counts:

* `block-max-splits`: per-block Boole-decomposition split budget in
anti-prenexing. Unlimited by default. Has no effect.

* `block-max-rounds`: anti-prenexing quantifier-block driver round cap.
Unlimited by default. Has no effect.

* `ba-decision-pins`: how many decided tau-algebra rows keep their key tree
alive across the step sweep of the interpreter, oldest released first. 4096 by
default. `0` disables the pinning (a raw count, not "unlimited"), and `get`
shows it as `none`.

* `cqe-max-clauses`: cap on the DNF clauses complete quantifier elimination
may distribute one scope into. Unlimited by default. Has no effect.

* `lgrs-max-vars`: above this many distinct variables, a partition of pure
bitvector equalities goes to the solver. It is not squeezed per width and
given a ground solution algebraically (`find_solution`, or
`find_minimal_solution` in minimum mode), whose Boole expansion is
exponential in the variables. `var = constant` conjuncts are read off before
the count. 8 by default.

* `block-squeeze-cap`: operand-set size above which block squeezing
declines and the general elimination runs instead. 64 by default; 0 is
unlimited. Has no effect.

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
[Pointwise revision details](#pointwise-revision-details)). On, it goes before
`revision-by-rules`. It is off by default.

* `revision-history-steps`: the played steps a run keeps for its revisions
(see [Pointwise revision details](#pointwise-revision-details)). An update
that names an older step by a fixed position, or whose past operators need one,
performs no update, nor does one that can depend on an older step it looks back
to, so keep at least as many steps as an update looks back; the past operators of the running specification are carried with the
run and need none. 32 by default; 0 keeps every step. A run drops a step once it is older than the last steps the option
names, so raising it during a run brings back no step already dropped.

* `output-prefer`: soft preferences on the outputs of each step, as
`stream=value` entries separated by commas, the first the strongest. A value
is written as in an input file (commas inside brackets, braces,
parentheses or double quotes do not separate entries), and `prev` asks for the value
the stream took at the step before. A step keeps all of them when it can, otherwise each one
in order that still leaves a move. Only the outputs the step solves for are
chosen this way; an output the strategy fixes, or a stream the step does not
solve, keeps its value. An output that the inputs of a step leave free drops
out of the step formula and takes 0, whatever its preference. Every move a step can make keeps the spec, so a
preference never changes a verdict or whether a step runs. It applies to `run`
and to programs `tau gen` builds, which read `TAU_OUTPUT_PREFER` when they
run. An entry without `=`, a name that is not an identifier, or an empty value
is an error; a value the stream's type does not parse is an error of the run.
In the REPL the value needs double quotes:
`set output-prefer "o1=1,o2=prev"`. Empty by default.

* `max-consistency-subsets`: no effect. The k-ary consistency subset checks
per atom group in LTL(ABA) synthesis are not capped: the walk is finite, and
only the `time-limit` or `memory-limit` stops it. 0 by default. (It used to
cap them at 4096 and turn an UNREALIZABLE verdict into UNKNOWN.)

* `max-cover-products`: no effect. The mixed-type coverage expansion of the
ABA oracle is not capped, and only the `time-limit` or `memory-limit` stops
it. 0 by default. (It used to cap it at 256 and keep a weaker verdict.)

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

* `ltl-refinement-rounds`: no effect. The ABA-oracle refinement of a
realizability check (each round blocks an infeasible strategy edge and runs
`ltlsynt` again) is not capped: it ends when a round adds no new blocking
clause, or at the `time-limit` or `memory-limit`. 0 by default.

* `ltl-self-check-steps`: steps of the run that checks a realizable verdict
(0, the default, is no check; the tests run with 64),
whichever procedure gave it (`realizable`, `sat`, the folding of
`-ψ`). The program `run` makes of the specification is run on generated
inputs, and each top-level clause of the formula the decision decides is
read on the trace from the step the decision starts it (see
[Lookback initialization](#lookback-initialization)). Each clause is read
in three values: violated, kept, or open. A clause the trace leaves open
counts as kept: an `always` it does not break, a `sometimes` it does not
meet, and a comparison that reads a step after the last one or before
step 0 (`o1[t+1]` at the last step), or whose truth on the values of the
run the solver does not decide, or changes with an uninterpreted constant the
run gave no value, unless the rest of the clause decides it.
Three findings make the answer an internal error, in which Tau contradicts
itself and asks for a bug report: a violated clause, which no correct
strategy produces ("the program of that verdict violates the
specification when run"); a run that stops before its last step ("could not
run step N: <reason>"); and a program the check cannot build ("could not be
built: <reason>"). One program that cannot be built is no finding: that of a
verdict decided part by part, on the parts of a conjunction that share no
output (see [Compositional synthesis](#compositional-synthesis)), which `run`
refuses (an unsupported operation): as a program it cannot express, such as
a part decided by the Tau fixpoints played inside the game of another part,
or as a game whose strategy fails `ltl-verify-strategy` with every
construction of ltlsynt (see [Strategy verification](#strategy-verification)).
Each part is then checked on a run of its own program: a finding in a part is
the finding, and with none the verdict stands, with a warning that `run`
refuses the program of the whole. Any other failure to build, or a
verdict the conjunction decided as one game, is a finding as before. A time or memory limit met during the check is no finding:
the answer is that limit's own error. The time limit of an nlang request
(`nlang-http-timeout`) is one. Nor is a program or setting the run
needs that is missing or not set up here, such as `ltlsynt` or the key of the
nlang oracle: the verdict stands, and a warning says that it was not checked,
or on which steps it was, and what was missing.
The strategy of a data game is built after the game's verdict, so building it
changes no verdict; when that strategy does not fit, the check does not run
and a warning says what stopped it. A game won on formulas that keep their
quantifiers gives its strategy over bitvectors, played online. Nor does it run for a formula
that looks back as many steps as the check runs, or more: the clause that
reads that far starts after the last step. A warning names the lookback and
the steps.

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

* `overflow-warnings`: Can be on/off. Warns after a realizability check where
a run reaches an operation without an exact value: a division by 0, the least number of
an `int[n]` divided by -1, and with `bv-widening` a subtraction below 0 or a shift that loses bits. On by default.

* `ltl-window-max-paths`: no effect. The multi-step window oracle walks every
strategy path of its depth, and only the `time-limit` or `memory-limit` stops
it. 0 by default.

* `ltl-max-observations`: no effect. The synthesis skeleton assumes away the
impossible joint values of every observation prop, however many there are
(3^n feasibility checks at most), and only the `time-limit` or `memory-limit`
stops it. 0 by default.

* `program-set-max-disjuncts`: the most intersections a specification
with `|||` is decided as, one by one. 64 by default. An
expression with more is decided as one specification. 0 = never split.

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
the safety pipeline can take, where `ltl-fixpoint-route` leaves it: by the
Tau fixpoints, or by the game, as every other temporal formula, the fixpoints deciding only what it leaves
open and a formula without streams. `fixpoints` by default. The same option is
`--ltl-safety-route` and `TAU_LTL_SAFETY_ROUTE`.
* `ltl-fixpoint-route`: whether a temporal formula is decided and run by the
game of its direct fixpoint reduction where it has one, without needing
`ltlsynt`.
On by default (see [Direct fixpoint route](#direct-fixpoint-route)). The same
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
`tau compile` carries as a table. 400 by default. A larger strategy is solved
as the program runs, and 0 never carries a table.

* `compile-build-timeout`: no effect. The cmake build of `tau compile` has no
timeout of its own: only the `time-limit` or `memory-limit` of the command
stops it. 0 by default. (It used to stop the build after 3600 seconds, whatever
limits the user had set.)

* `bf-dependence-max-nodes`: cap on the BDD nodes the syntactic variable
simplification builds to tell whether a Boolean function depends on a
variable. 65536 by default. 0 = unlimited. Past it the question stays open,
and the variable goes to the slower simplifications.

* `log-max-nodes`: most nodes of a formula a debug or trace line prints,
counting a shared subterm once per occurrence. 10000 by default. 0 =
unlimited. A larger formula prints as `<formula of more than N nodes>`, so a
log line over a blasted formula, whose shared subterms unfold exponentially,
stays fast.

A change of a count, of `preprocessing` or of an option of an algebra between
two queries drops the verdict memos. The next `sat`/`realizable` is then
decided under the new budgets, not answered from the old ones. A retired
count with no effect, such as `ltl-refinement-rounds`, is not one of them:
changing it keeps the memos and the synthesis caches.

Each Boolean algebra in the pack can declare options of its own, named
`<ba>-<option>` (`ba-<option>` for the tau algebra, whose options are listed
above). They exist when that BA is part of the build, and
`set`/`get`/`enable`/`disable`/`toggle` take them like every other option.
The options of `qlt` and `hsb` are listed in
[Options and the environment](#options-and-the-environment), and those of
`nlang` in [its section](#nlang--natural-language-boolean-algebra-experimental).
bv, for example, declares:

* `bv-blasting`: its own predicate-blasting switch. On by default, but it
works only while the master `preprocessing` above is also on. Has no effect.
* `bv-blastdepth`: blast-block re-entry nesting cap in anti-prenexing.
Unlimited by default. Has no effect.
* `bv-case-split`: the bitvector case split. A quantified bitvector variable
that occurs only in comparisons against constants of its type is eliminated
by one witness per cell those constants cut the domain into, before any
quantifier block forms. On by default. Has no effect.
* `bv-case-split-max-tests`: cap on the constants a quantified bitvector
variable may be tested against for the case split. Unlimited by default.
Has no effect.
* `bv-case-split-max-growth`: cap on the nodes the case split may build, as a
multiple of the formula it splits. Variables tested in one shared condition
multiply each other's cells, so past the cap a variable is left to the rest
of the pipeline. 16 by default, 0 = unlimited. Has no effect.
* `bv-definitional-elimination`: substitute an existentially quantified
bitvector variable that a total definition in its scope determines -- a bare
equation, or clauses `D_i || x = c_i` whose guards cover every case -- where
it is read, and drop its binder, before the case split. On by default.
Has no effect.
* `bv-defelim-max-clauses`, `bv-defelim-max-atoms`, `bv-defelim-max-subset`
and `bv-defelim-max-rounds`: the caps of that elimination, on the flattened
clauses per conjunct, the guard atoms per propositional check, the
clause-subset size and the rounds per block. 16, 18, 4 and 256 by default,
0 = unlimited, except for the atoms, where 0 = 30 and a value above 30 is
refused. Has no effect.
* `bv-quantifier-free-decision`: decide a closed bitvector formula whose
binders are all of one kind without quantifiers. On by default.
* `bv-blasting-max-nodes`: the BDD nodes one predicate blasting may build
before it declines. 500000 by default, 0 = unlimited. Has no effect.
* `bv-bitblast-max-width`: the widest bitvector a question may hold to be
decided on its bits. 16 by default. 0 leaves every question to the solver.
A question with `fex` or `fall` is tried on its bits at any width, within
`bv-bitblast-max-nodes`: the solver often cannot decide one.
* `bv-bitblast-max-nodes`: the BDD budget, in nodes in use at once, of the
decision on the bits of values of at most `bv-bitblast-max-width` bits.
1048576 by default. 0 leaves every question to the solver.
* `bv-bitblast-qf-max-nodes`: the BDD budget, in nodes in use at once, of
the decision on the bits of the quantifier-free matrix of a closed question,
before the solver takes the matrix. 16384 by default. 0 leaves every
matrix to the solver.
* `bv-solve-timeout`: the most seconds a bitvector question may take, on its
bits and in the solver. Past it the command that asks it gives no answer and
reports the limit: `bitvector time limit reached (bv-solve-timeout, N s)`.
0 by default = no limit.
* `bv-widening`: the
[exact, widened bitvector arithmetic mode](#exact-widened-arithmetic-mode).
Off by default.
* `bv-max-width`: no effect. Widening computes up to the widest bitvector
type, `bv[65535]`, and a width past it is an error. 65535 by default; `set
bv-max-width 0` sets that again.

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

* `<name> [: <type>] := in console | in file(<filename>)`: defines an input stream
variable. The input variable can read values from the console or from a provided
file. A value is written bare (`3`, `#x01`) or as a specification writes a
constant (`{ 3 }:qlt`, `{ #x01 }:bv`); the type after the braces must be the
stream's type or its family.

* `<name> [: <type>] := out console | out file(<filename>)`: defines an output
stream variable. The output variable can write values to the console or into a
file.

In both cases `<name>` is any stream name and `<type>` is a type of the pack (`tau`, `sbf`, `bv[n]`, `int[n]`, `float[e,p]`, `qint`, `qlt`, `hsb`, `nlang`) or an abstract data type
(see [Streams](#streams) and [Type system](#type-system)). If the type is omitted
the stream is left untyped and its type is inferred on use. For example:

```
i1 : tau := in console
o1 : tau := out console
sensor : bv[8] := in file("samples.in")
```

A type or a direction that type inference finds for a stream lasts for the
command line it is found in; the next line infers it again, so an earlier
question never changes the meaning of a later one. What lasts in a session is
what a line defines: a stream declaration (with its type and direction), a
definition in force (with the types of the streams it uses; a definition
replaced since no longer counts) and an ADT type. A stored formula (`%1`)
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
`ltl`, `explain`, `subformulas` and `unrealizable_core` are only printed. A result equal to the last entry keeps that entry's position instead
of taking a new one. You can also store well-formed Tau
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
  place of `&` would make it *since*. Keeping the sign costs one character
  in `yS&z` and none when it replaces a space. The same rule covers words
  such as `until` spelled by several factors and calls that can be formulas.
* In `x <= (fall b1 Sy) <= z` with `charvar` off, the parentheses keep
  `Sy` together. They add two characters.
* In `f(x)fallback&g(z)` the letters of `fallback` are factors. In
  `n&o1[0]:sbf = 0` the `n` is a factor too. Each sign replaces a space.
* In `(p() fallback first) U z = 0`, the call ends before `U`. The
  parentheses add two characters. This also applies to `last`.
* In `g((fex b2, b1 b2 b1))`, the two binders belong to one argument.
  One pair of parentheses adds two characters for the whole list.
* A quantifier inside a call or a fallback starts a new list. For example,
  `f(fex b1 b1)` needs `fex ` where a stray comma and space would leave
  the binder missing. The extra length is the keyword length minus one.
* A term printed as the main expression of a specification keeps its type
  just as it does on its own. For example, `1:sbf` adds four characters
  to distinguish it from the default `1` of type `tau`.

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
The result must remain well-typed: a replacement whose type conflicts with the
matched context (e.g. `s x:sbf & y:sbf = 0 [x:sbf / z:bv[16]]`, or mismatched
bitvector widths) is rejected at substitution time instead of storing an
ill-typed expression. Untyped expressions carry the default type (`tau`) and
an unannotated replacement adopts the matched context's type
(`s x:sbf & y:sbf = 0 [x:sbf / z]` yields `zy = 0` with `z` typed `sbf`).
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
	* `--<type>`: uses the given type (`sbf`, `tau`, `bv[8]`, ...) for the
	variables and functions the formula leaves untyped. A constant other than `0` and `1`, with or
	without braces, and an arithmetic operation need a type in the formula: `solve --bv[8] (x > {3}:bv[8])`. A formula that names another type is refused, and so
	is a quantified variable without its own annotation, which is `tau`.

  With an option, put the formula in parentheses: `solve --min (x = y)`.
  Without them, `--` reads as two semantic operators `-` before the
  formula, which `solve` refuses.

  Every value in the assignment is a constant: `solve x:bv[2] = y:bv[2]`
  answers `x := { 3 }:bv[2]` and `y := { 3 }:bv[2]`, where `lgrs` gives the
  reproductive solution `x := x|y`, `y := x|y`. An
  ordering system over `qlt` is solved as a whole, so related variables get
  distinct values (`solve x:qlt < y:qlt` gives `x` a smaller value than `y`),
  and its model is checked against every atom before it is printed. A `qlt`
  variable always gets one point (see the `qlt` section).

  The first appearance of a name counts even inside a value, before
  simplification. For example,
  `solve --min ({ <:s>:qlt = 1 }:tau != 0 || (x:qlt = 1 && <:s>:qlt = 0))`
  minimizes `<:s>` first and gives `<:s> = 0`, `x = 1`. A call counts as the
  text of its definition: after `p() := <:s>:bv[1] != <:r>:bv[1]`,
  `solve --min (p())` minimizes `<:s>` first, as that text does. A name appearing
  only inside a value also counts, so a string there rules out both
  `--min` and `--max`. An extreme solution gives every coordinate, even
  one left free by the chosen alternative. For example,
  `solve --max (x:sbf = 1 || y:sbf = 1)` gives both variables the value 1.

  When `solve` splits a set of programs by testing an output, the test
  uses values of the output type. A test on a string output can read
  `o1[0]:str = { "" }:str`. The printed solution can be used as a value
  in another command.

* `lgrs <repl_memory|tau>`: computes a least general reproductive
solution (LGRS) for the given equation. An equation, or any formula, that
simplifies to `T` (`lgrs x:sbf = x:sbf`) gets the identity on its free
variables, `x := x`, and one that simplifies to `F`
(`lgrs (z:sbf ^ z:sbf) = 1:sbf`) gets `no solution`, as any other
unsatisfiable equation does. Through a definition the argument is simplified
before `lgrs` sees its variables, and `T` gives an empty solution block: every
value is a solution. Any other formula is refused, since `lgrs` takes one
equation between Boolean terms (not `x:sbf = 0 && y:sbf = 0`, nor a
disequation), and so is an equation of a type that is not a Boolean algebra,
such as `qlt`. The cofactor method used by `lgrs` requires fixed
coefficients. When a value in the equation reads an unknown of the equation, as in
`<:c>:tau = { G o1[t] = 0 && <:c>:tau = 0 }:tau`,
`lgrs` first checks whether the equation is unsatisfiable. If so, it
reports no solution. Otherwise it refuses the dependent coefficient.
A name that only a value reads is part of a coefficient: `lgrs x:tau = { G o1[t]:sbf = <:c>:sbf }:tau`
gives that value for `x`, whatever `<:c>` is. Where only some values of such a name leave a
solution, the equation is refused.
Use `solve` to ask for a particular solution.

* `normalize|n <repl_memory|rr|ref|tau|term>`: normalizes the given expression. See
the TABA book for details.

* `qelim <repl_memory|tau>`: eliminates the non-temporal quantifiers in the given
expression.

* `realizable <repl_memory|tau|rr|term>`: checks whether a winning system strategy
exists for every input sequence and prints `T` or `F`, or an error that names
why there is no verdict: a refusal with its reason, the user's error, an
internal or configuration error (for example a missing `ltlsynt`), or a
limit (`time-limit`, `memory-limit`, `bv-solve-timeout`), or one of the cases
that are not decided (see [Satisfiability](#satisfiability)). A
specification with semantic operators (see
[Program-level combination of
specifications](#program-level-combination-of-specifications)) is `T` when
some program is in its set. A term of type tau is a value: `realizable
{G o1[t]:sbf = 0}:tau` asks whether some program is in it. Such a term is built of
constants; one with a variable is refused.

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
so. A past operator (`O`, `H`, `S`) reads the given steps too, so every value it reads there
has to be given. Both formulas are written out: `%N` does not stand for one of them, and a
formula that ends in a call, as `p(o1[t])`, needs the values in parentheses, as in
`realizable G p(o1[t]) after (o1[0] = 1)`, since the letters of `after` would be read as variables
beside it. The library
has the same question as `realizable_after`.

* `unrealizable <tau> after <values>`: the complement of it.

* `unrealizable <repl_memory|tau|rr|term>`: the complement of `realizable`; an
error of `realizable`, an UNKNOWN among them, is its error too.

## **Normal forms**

Also, the Tau REPL includes several transformation procedures to standard forms.
The syntax of the commands is as follows:

* `dnf <repl_memory|tau|term>`: computes the disjunctive normal form of the given
expression.

* `cnf <repl_memory|tau|term>`: computes the conjunctive normal form of the given
expression.

* `nnf <repl_memory|tau|term>`: computes the negation normal form of the given expression.

* `mnf <repl_memory|tau|term>`: computes the minimal normal form of the given expression,
a disjunctive normal form that is made shorter: `mnf a & b | a' & c | b & c` gives `ab|a'c`,
where `dnf` keeps `bc`. It is not always the shortest one.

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
position and prints it. An `n` past the last subformula is an error naming
how many there are.

A selection is an expression like any other, so every command works on it,
and `substitute` puts a result back. With `x = 0 && ex y (y = 0 && x = 1)` at
`%1` (printed with its bound variable named `b1`), `select 5 %1` stores the
quantified part at `%2`, `qelim %` stores
`x = 1` at `%3`, and `s %1 [%2 / %]` replaces the quantified part of the
original by it: `x = 0 && x = 1`.

## **Specification execution**

Finally, you can run a given Tau specification. The syntax for the commands is:

* `run|r <repl_memory|tau|term>`: runs the given Tau specification; one with
semantic operators runs as its compiled specification, whose hidden streams are
solved every step and never printed. A term of type tau runs the same way,
as the specification compiled from its set of programs. At a prompt for an input value, `q` or `quit`
ends the run, unless the stream's type reads the word as a value: an `sbf`
stream reads `q` as the variable `q`, and there `quit.` ends the run.

  A step asks for the inputs that the specification still reads there beside
  the values already played, in the order of their names, compared character
  by character: `abe` before `zed` and `i10` before `i9`, whatever the order of
  their declarations. When the values of a run come through a pipe, one line
  each, the lines must stand in that order. An input that is read only under
  `[t > 0]` has no line for step 0, and one that is read in
  `o1[t] = i1[t] || ([t > 0] && o2[t-1] = 1)` has none for the step after an
  `o2 = 1`. An input with a file of its own (`in file(<filename>)`) does not
  depend on the order. The first line of the file belongs to step 0, and every
  step after it has a line of its own, also one that does not read the stream:
  its line is skipped.

* `run N steps <repl_memory|tau>` (or `run N step`): runs the specification for exactly `N` steps
and keeps the session; `run N steps` continues the stored session for `N` more
steps and a bare `run` continues it until it ends or needs input. A step that
fails, for instance on an output file that cannot be written, ends the run and
prints the error.

* `stop`: discards the stored run session.

* `memory`: prints the stored run session's current variable-to-value map.

* `unrealizable_core <repl_memory|tau|term>`: prints a subset-minimal set of the
  top-level conjuncts of a specification that is already unrealizable
  (`always (A && B)` counts as `always A` and `always B`), the REPL form of
  `api::unsat_core`; it prints `realizable` for a realizable specification.
  Every statement starts at step 0, as for `realizable` (see
  [Lookback initialization](#lookback-initialization)): `always o1[t] = 1`
  meets `o1[0] = 0` at step 0. A specification whose read before step 0 the
  rule there does not decide is refused, naming the read, and gets no core.
  The conjuncts are those the start at step 0 writes: `always B` over a
  lookback k counts as its instances at the steps before k and
  `always ([t > k-1] -> B)`. Every subset it checks keeps the one start that
  reading ahead gives the always part: dropping a conjunct does not start
  the others earlier.

* `explain <repl_memory|tau|term>`: says why a specification is unrealizable. It
  prints the unrealizable core, then the environment's counter-strategy
  against the core: an automaton over props it names with their atoms
  (`p0 := i1[t]:bv[1] = 0`), which picks the inputs of a step from the outputs
  before that step. A core with no model loses for the system whatever the
  inputs: its counter-strategy is `any inputs`. When there is none to print,
  `no counter-strategy:` says why: the environment's strategy is no finite
  automaton, or the core went to the [LTL pipeline](#realizability-algorithm),
  whose data game and safety fixpoints build none, and ltlsynt gave none. A
  time limit met there ends the command with that limit's error.

* `ltl <repl_memory|tau|term>`: prints how a formula with temporal operators is
  decided, and the verdict `realizable` gives. Where the
  [direct fixpoint route](#direct-fixpoint-route) decides it, that is the
  comparisons the formula reads (`p0`, `p1`, ...), the game (its positions, who
  moves at each and with which priority, and the condition of each move) and
  the finite machine of the strategy that wins it, or that the environment
  wins. The parts of a conjunction that share no output have a game each. For
  what goes to the [LTL pipeline](#realizability-algorithm) it prints the data
  atoms, the propositional skeleton (with the temporal testers of `S` and
  `T`), the first ltlsynt round, its strategy automaton and the feasibility
  checks of its edges; the trace says so when the verdict differs from the
  first round's. The last lines before the verdict say how `run` executes the
  formula: the synthesized safety formula, or the strategy of the data game.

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
the panel and `Ctrl+C` stops the running command: that REPL ends, and the
next command starts a new one.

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


# **Developer infrastructure for ω-categorical synthesis**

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
`unsat_core`, `solve`, `can_extend`) leave no type behind, so nothing needs a reset
between them. What does stay is what is registered on purpose, the definitions and
stream declarations of `get_definition`, and the types that reading a specification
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
`unsat_core` returns a
subset-minimal set of the parts the start at step 0 writes for a
specification (its top-level conjuncts when it reads no step before 0) that is already
unrealizable (or unsatisfiable), and `reset` returns the process to a fresh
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
state (`current_spec`, `spec_revision`, `time_point`,
`admissible_outputs`), and `last_update` tells what became of the last update.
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
realizability=True)` returns a `tau.result` whose value is a subset-minimal
list of the parts the start at step 0 writes (the top-level conjuncts
when nothing reads before step 0)
(`always (A && B)` counts as `always A` and `always B`) that is already
unrealizable, or unsatisfiable with `realizability=False`; the list is empty
for a spec with no conflict. A decision and a build leave the stream types of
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
[`bindings/js/tests/budgets.js`](bindings/js/tests/budgets.js) calls each
setter the module binds.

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

This is a short list of known issues that will be fixed in a subsequent release:

* Simplification and performance:
  * Equalities between variables are propagated only through plain
    conjunctions and disjunctions, not under quantifiers, temporal operators,
    `->`, `<-`, `<->`, `^^` or `?:`, so such formulas can grow before they simplify.
* The satisfiability fixpoint search and the eventual-flag search have no
  step cap: on every built-in algebra but `nlang` they reach their fixpoint,
  and the time limit and the memory limit bound them. The fixpoint enumeration
  of recurrence relations has no cap on its steps either: a recurrence whose
  steps keep changing without reaching a fixpoint or a loop runs until the
  `time-limit` or the `memory-limit` of the command is reached, or is refused as
  undecided when comparing its steps over the traces takes too much work (see
  [Functions and predicates](#functions-and-predicates)).
* A fixpoint call of a recurrence relation with several offset indexes follows its
  first index only, the others at 0 (see
  [Functions and predicates](#functions-and-predicates)).
* `pnf` gives no prenex normal form for a formula with both a quantifier and
  `always`, `sometimes` or another temporal operator: it refuses it with an
  `unsupported_operation` error. There is no algebraic normal form (`anf`).
* LTL-specific:
  * Write the time index on every stream: `G(o1[t]:sbf = i1[t]:sbf)`. Without
    it `o1` and `i1` are ordinary variables, not streams: `G(o1:sbf = i1:sbf)`
    parses, but `realizable`, `run` and the other specification commands
    refuse it ("i1, o1 are free variables").
* `output-prefer` does not reach an output that the inputs leave free at a
  step: such an output takes 0, whatever its preference
  (`always (o1[t]:bv[1] = 1 -> i1[t]:bv[1] = 1)` with `i1` at 1 and
  `--output-prefer o1=1` writes `o1` as 0).
* The WebAssembly build has no `bv`, `hsb` or `nlang` type, cannot run
  `ltlsynt`, and its `tau compile` builds no program.


# **Future work**

* **Performance**: faster normalization and satisfiability checking of Tau
  specifications, including the normalization of Boolean functions and of
  Boolean equations.
* **General Boolean functions**: streams, constants and definitions with Boolean
  functions over an arbitrary base Boolean algebra as values. Today only variables bound
  by `ex` and `all` and the unknowns of `solve` range over them (see [Quantifiers over Boolean functions](#quantifiers-over-boolean-functions)),
  and the values of streams are simple Boolean functions (`sbf`, functions over {0,1}).
* **Term algebras**: support for term algebras (theory of trees) as a concrete
  domain — decidable ω-categorical theories admitting quantifier elimination.
* **`qint`**: extend the reactive-synthesis oracle over `qint`.
* **Boolean-function quantifiers in LTL synthesis**: `fall` and `fex` over
  arithmetic inside temporal formulas.
* **Pointwise revision**: more refined ways of building the revised
  specification.
* **`nlang` in WebAssembly**: an HTTP transport for the `nlang` oracle in the
  WebAssembly build, which leaves `nlang` out because curl has no wasm port.
* **Compile times**: extend the explicit template instantiations of
  `src/instantiate_pack.cpp` to more of the heavy pipeline templates.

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
