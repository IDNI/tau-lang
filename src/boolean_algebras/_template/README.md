# Skeleton Boolean algebra

Copy this directory to start a new BA, in-tree or out-of-tree. `my_ba` is the
two-element Boolean algebra — the smallest thing that satisfies the descriptor
surface, so what remains after you strip it is exactly what a BA must provide.

## Files

| file | what it holds |
|---|---|
| `my_ba.h` | the value type, the parse declaration, and the includes that pull the rest in |
| `my_ba.tmpl.h` | the type tree naming the algebra, and constant parsing |
| `my_ba_descriptor.tmpl.h` | the descriptor — the only interface core uses |
| `my_ba_ba_hooks_ext.tmpl.h` | optional rewrite hooks; delete it if the algebra has none |

There is deliberately **no `ba.cmake` here**: `cmake/tau_bas.cmake` globs
`src/boolean_algebras/*/ba.cmake`, so a manifest in this directory would
register a phantom BA in every build. Write one when you copy the directory.

## In-tree

1. `cp -r src/boolean_algebras/_template src/boolean_algebras/<id>` and rename
   the files, the include guards, and `my_ba` to your value type.
2. Add `src/boolean_algebras/<id>/ba.cmake`:

   ```cmake
   set(TAU_BA_ID <id>)
   set(TAU_BA_TYPE <value type>)
   set(TAU_BA_HEADER boolean_algebras/<id>/<id>.h)
   # optional, each relative to this manifest:
   # set(TAU_BA_SOURCES boolean_algebras/<id>/<id>.cpp)
   # set(TAU_BA_GRAMMAR parser/<id>.tgf)
   # set(TAU_BA_TESTS tests/test_<id>.cpp)
   # set(TAU_BA_LINK_LIBS <target>)
   # set(TAU_BA_REQUIRES_PACKAGES <package>)
   # the store targets this BA does not support, with a reason each:
   # set(TAU_BA_UNSUPPORTED_TARGETS wasm32-emscripten)
   # set(TAU_BA_UNSUPPORTED_REASON_wasm32-emscripten "curl has no wasm port")
   ```

   Sources, grammar and suites are all the plugin's own: `<id>/parser/<id>.tgf`
   is generated into the build tree when the BA is in the pack, `<id>/tests/`
   is registered then too, and a suite needing another algebra says so with
   `set(TAU_BA_TEST_REQUIRES_test_<name> bv qlt)`. A target named in
   `TAU_BA_UNSUPPORTED_TARGETS` drops the BA from the default pack for that
   target and prints `TAU_BA_UNSUPPORTED_REASON_<target>`; naming the BA in an
   explicit `-DTAU_BAS=` is fatal with the same reason.

3. Configure: the BA is in the default pack, after the BAs
   `TAU_BAS_DEFAULT_ORDER` (`cmake/tau_bas.cmake`) names, and
   `./dev preset devel -DTAU_BAS=tau,sbf,<id>` builds a small pack of it.

Nothing else in the tree needs editing — the manifest is discovered by glob and
the descriptor is found by specialization.

## Out-of-tree

Keep the directory anywhere and register it before the pack is resolved:

```cmake
tau_register_ba(<id>
    PATH    /abs/path/to/<id>
    HEADER  <id>.h
    TYPE    <value type>
    GRAMMAR parser/<id>.tgf
    SOURCES <id>.cpp
    TESTS   tests/test_<id>.cpp
    LINK_LIBS <targets…>)
```

It takes the keys of a manifest, relative to `PATH`, including
`UNSUPPORTED_TARGETS` with `UNSUPPORTED_REASON_<target>`; a suite's
`TAU_BA_TEST_REQUIRES_<suite>` is set before the call. An id another BA has is
an error. Pass the file holding that call as
`-DTAU_EXTERNAL_BAS=/abs/path/register.cmake`; `tests/external_ba/` is a working
example, run by `scripts/test-external-ba.sh`.

## The descriptor

`ba_descriptor_complete` in `boolean_algebras/ba_descriptor.h` lists the
mandatory members, one `requires` per line, so a missing one is reported
against the line that names it. Assert it for your pack with:

```cpp
static_assert(assert_pack_descriptors_complete<my_node_t>());
```

`tests/unit/test_ba_descriptor_pack.cpp` asserts it for this skeleton, and
for `tests/external_ba/`, in every build.

The skeleton derives from `ba_descriptor_named`
(`boolean_algebras/ba_descriptor_named.h`), which gives `matches_type`,
`type_tree` and `owns_type` from `type_name`, and an `is_closed` answering
`true`. It holds no optional capability, so it never makes one appear; a BA
whose type carries a parameter, as `bv[8]` does, writes those members itself.

`my_ba` is finite, so its descriptor holds the finite row: `modular_width`,
`modular_bits` and `modular_constant`. For an atomless algebra or an
ω-categorical theory drop the three and set `atomless` or `non_aba_omcat`.

Capabilities beyond that surface are optional and probed by named concept,
never by BA name. The two most common: `can_host_bool` if one of your types can
hold a plain 0 or 1 (add `bool_carrier_type()` when that is not your
`type_tree()`), and both `arith_ops` and `solve` if the algebra brings
arithmetic terms and its own decision procedure — that pair alone turns the
arithmetic pipeline on. The whole surface, each member with the rule the pack
resolves it by, is the table in `docs/adding_base_bas.md`.
