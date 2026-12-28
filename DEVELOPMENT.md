![The TAU logo](/docs/images/tau_logo.svg)

Tau advances formal methods by removing coding from the process, while expanding its industrial capability, reliability and ease of maintenance. Tau enables you to automatically create the most complex, provably correct software, by simply writing sentences about what you want the software to do.

Tau Language is able to embed and extend the most powerful decidable knowledge representation languages, logics, and Boolean algebras to describe states in the specification.

This document covers general remarks for the development and testing of the Tau Language and the Tau Language API.

# General remarks

Throughout all the code we use the following tags to denote different types of tasks or notes: `TODO`, `DOING`, `IDEA`, `FIXME`, `REVIEW`, `DOCUMENTATION`, and `MARK`. A priority subtag is added in parentheses:

- `(IMPORTANT)` — main tasks of the project
- `(HIGH)` — important missing functionality or improvements
- `(MEDIUM)` — code quality and testing improvements (not missing functionality)
- `(LOW)` — minor quality improvements
- `(VERY LOW)` — lowest priority polish

# Building

Check the `README.md` for full platform-specific instructions, and the "Build Commands" section of [AGENTS.md](AGENTS.md) for every preset and option. Quick build summary:

## Release build

```bash
./dev preset release-tests
```

`release` builds with `-O3 -DNDEBUG` into `build/release/`. It compiles every `DBG(...)` block out, so an assert never fires there. Verify a change in this build.

## Devel build

```bash
./dev preset devel-tests
```

`devel` is the unoptimized build for quick checks, into `build/devel/`. It builds with `-O0 -DDEBUG -g0`: `assert()` and every `DBG(...)` block stay live, the `LOG_ENABLED_CHANNELS` list of `src/logging.h` applies as with `-DTAU_LOG_CHANNELS=ON`, and the binary runs slowly. Like `release`, it caches costly computations (`TAU_CACHE=ON`) and builds no benchmarks.

The `debug` presets build with `-O0 -DDEBUG -ggdb3` into `build/debug/` and turn caching off (`TAU_CACHE=OFF`). They exist for gdb sessions only: never build, test or verify with them.

## Other build types

- **`RelWithDebInfo`** (`./dev preset relwithdebinfo`, into `build/relwithdebinfo/`) — `-O3 -DNDEBUG -g`, enables `TAU_CACHE`, builds benchmarks.
- **`Coverage`** (the `coverage` preset: gcc, into `build/coverage-gcc/`) — instruments with `--coverage` and builds every test suite. `./dev coverage` builds it, runs its tests and writes the `lcov`/`genhtml` report into `build/coverage-gcc/coverage/`.

## Useful CMake options

| Option | Default | Description |
|--------|---------|-------------|
| `TAU_BUILD_TESTS` | OFF | Build all test targets (unit, integration, API, REPL) |
| `TAU_BUILD_EXECUTABLE` | ON (if nothing else selected) | Build the `tau` REPL/interpreter |
| `TAU_BUILD_STATIC_LIBRARY` | OFF | Build `libTAU.a` in the default build and install the tau SDK (`libTAU.a`, headers, `TauConfig` and the `tau compile` script) under `<libdir>/tau/sdk/<platform>` |
| `TAU_BUILD_SHARED_LIBRARY` | OFF | Build `libTAU.so` |
| `TAU_BUILD_BINDING_PYTHON_NANOBIND` | OFF | Build the nanobind Python binding |
| `TAU_BUILD_BINDING_PYTHON_CTYPE` | OFF | Build the ctypes Python C ABI shim |
| `TAU_USE_CCACHE` | ON | Use ccache for faster rebuilds |
| `TAU_PACK_SHARDS` | 8 or 0 | Compile the engine's templates once, in this many units; `0` compiles them in one unit and again in every unit that uses them. A build with C++ tests compiles one more unit for each small set of algebras that suites use. By default 8 on 64-bit Linux with the default algebras, with gcc or in optimized builds with clang, else 0 |
| `TAU_SPLIT_HEADERS` | OFF | For a folder in which the engine is changed and built again and again; with `TAU_PACK_SHARDS`, clang and Python 3: compile each larger function template of the engine in one unit only, so that a change inside a function rebuilds one unit instead of nearly all. The build does the cutting (`cmake/tau-split.cmake`); a new function needs no entry anywhere |
| `TAU_TEST_PCH` | ON with clang and gcc | Precompile the headers every C++ suite includes first |
| `TAU_ADDRESS_SANITIZER` | OFF | Build with ASan |
| `TAU_LOG_CHANNELS` | OFF | Enable debug/trace logging channels |

# Executables

The following executables are built from `src/CMakeLists.txt`:

- **`tau`** — the main REPL and interpreter. Reads specs from files or stdin, runs the interactive REPL with command history, normalization, satisfiability checking, and specification execution.
- **`tau compile`** — the ahead-of-time compiler is a verb of the `tau` binary, not a separate executable. `tau compile spec.tau [-o exe] [-c c++-compiler]` synthesizes the spec, emits `spec.tau.build/` (a driver `main.cpp` plus a `CMakeLists.txt` that finds the tau SDK, by default the running tau's, and links `TAU::TAU`) and builds a standalone executable that steps the strategy like `tau spec.tau` does. Emitting a C++ header with the synthesized class is the library API (`build_program_desc` + `emit_program`, `src/cpp_codegen.h`).

# Testing

Build and run the full test suite in `release`, once, before a commit:

```bash
./dev preset release-tests run
```

Run the tests matching a pattern from the project root, in a build of that preset (`devel-tests` while iterating):

```bash
ctest --preset release-tests -R <pattern> --output-on-failure
```

Individual test categories can be enabled separately via `TAU_BUILD_UNIT_TESTS`, `TAU_BUILD_INTEGRATION`, `TAU_BUILD_API_TESTS`, `TAU_BUILD_REPL_TESTS`, and `TAU_BUILD_BENCHMARK`.

`tau_eval` (`tests/unit/tau_eval.cpp`) is a standalone evaluator for scripted fuzz testing: it prints `REALIZABLE`, `UNREALIZABLE` or `PARSE_ERROR` for one formula. No test uses it, and the default build leaves it out; a build with the unit tests makes it on demand with `cmake --build <build dir> --target tau_eval`.

# Architecture

See the "Architecture" section of [AGENTS.md](AGENTS.md) for the module map, and `docs/tau_tree.md` for the tree representation.

[`docs/design/`](docs/design/README.md) says why the larger parts are built the way they are: what was considered and not taken, and what must stay true when they are changed.

# Contributing

See `docs/adding_base_bas.md` for how to add a new Boolean algebra, and the "Code Conventions" section of [AGENTS.md](AGENTS.md) for the annotations and file layout conventions.
