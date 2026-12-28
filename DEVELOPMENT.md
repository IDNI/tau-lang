![The TAU logo](/docs/images/tau_logo.svg)

This guide covers building and testing Tau and its API. For the language and command line see the [README](README.md).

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

The `debug` presets use `-O0 -DDEBUG -ggdb3` in `build/debug/` and keep the default `TAU_CACHE=ON`. Reserve them for gdb sessions.

## Other build types

- **`RelWithDebInfo`** (`./dev preset relwithdebinfo`, into `build/relwithdebinfo/`) uses `-O3 -DNDEBUG -g`. Like the other native presets it keeps caching on and leaves benchmark tests off by default.
- **`Coverage`** (the `coverage` preset: gcc, into `build/coverage-gcc/`) — instruments with `--coverage` and builds every test suite. `./dev coverage` builds it, runs its tests and writes the `lcov`/`genhtml` report into `build/coverage-gcc/coverage/`.

## Useful CMake options

| Option | Default | Description |
|--------|---------|-------------|
| `TAU_BUILD_TESTS` | OFF | Build unit, integration, API and REPL tests |
| `TAU_BUILD_BENCHMARK` | OFF | Build the executable and include benchmark tests |
| `TAU_BUILD_EXECUTABLE` | ON (if nothing else selected) | Build the `tau` REPL/interpreter |
| `TAU_BUILD_STATIC_LIBRARY` | OFF | Build `libTAU.a` in the default build and install the tau SDK (`libTAU.a`, headers, `TauConfig` and the `tau compile` script) under `<libdir>/tau/sdk/<platform>` |
| `TAU_BUILD_BINDING_PYTHON_NANOBIND` | OFF | Build the nanobind Python binding |
| `TAU_BUILD_BINDING_PYTHON_CTYPE` | OFF | Build the ctypes Python C ABI shim |
| `TAU_USE_CCACHE` | ON | Use ccache for faster rebuilds |
| `TAU_PACK_SHARDS` | 8 or 0 | Compile the engine's templates once, in this many units; `0` compiles them in one unit and again in every unit that uses them. A build with C++ tests compiles one more unit for each small set of algebras that suites use. By default 8 on 64-bit Linux with the default algebras, with gcc or in optimized builds with clang, else 0 |
| `TAU_SPLIT_HEADERS` | OFF | With pack shards, clang and Python 3, compile eligible large templates separately. See [Build Commands](AGENTS.md#build-commands) for exclusions and rebuilds. |
| `TAU_TEST_PCH` | ON with clang and gcc outside MSVC and Emscripten | Precompile the headers every C++ suite includes first |
| `TAU_ADDRESS_SANITIZER` | OFF | Build with ASan |
| `TAU_LOG_CHANNELS` | OFF | Enable debug/trace logging channels |

# Executables

The `tau` executable includes the compiler.

- **`tau`** — the main REPL and interpreter. Reads specs from files or stdin, runs the interactive REPL with command history, normalization, satisfiability checking, and specification execution.
- **`tau compile`** synthesizes a strategy and builds a standalone executable. See [Generate and compile a spec](README.md#generate-and-compile-a-spec-tau-gen-tau-codegen-tau-compile) for artifact paths and compiler selection. To emit a C++ header with the synthesized class, use `build_program_desc` and `emit_program` in `src/cpp_codegen.h`.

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

# Architecture

See the "Architecture" section of [AGENTS.md](AGENTS.md) for the module map, and `docs/tau_tree.md` for the tree representation.

[`docs/design/`](docs/design/README.md) says why the larger parts are built the way they are: what was considered and not taken, and what must stay true when they are changed.

# Contributing

See `docs/adding_base_bas.md` for how to add a new Boolean algebra, and the "Code Conventions" section of [AGENTS.md](AGENTS.md) for the annotations and file layout conventions.
