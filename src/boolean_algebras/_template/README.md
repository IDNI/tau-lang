# Skeleton Boolean algebra

Copy this directory to start a new BA, in-tree or out-of-tree. `my_ba`
uses a Boolean field to exercise the descriptor. Its atomless classification
and splitters are placeholders. For a two-element algebra use the width-one
classification and operations in `tests/external_ba/ext_ba.h`.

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

For a handwritten parser, keep `ba_descriptor_named`. It derives the type
operations from the name in `TAU_BA_LITERALS` and assumes closed constants.
Keep `ba_canonical_ends` when syntax decides both one and zero.

For a generated grammar, follow `qint/qint_descriptor.tmpl.h`.
`ba_literal_descriptor` supplies the named base, the truncation check,
priority, witness order and identity rewrites, and `TAU_BA_PARSE` the parsing.
The other helpers are independent. See [One named type](../../../docs/adding_base_bas.md#one-named-type).

Capabilities beyond that surface are optional and probed by named concept,
never by BA name. The two most common: `can_host_bool` if one of your types can
hold a plain 0 or 1 (add `bool_carrier_type()` when that is not your
`type_tree()`), and both `arith_ops` and `solve` if the algebra brings
arithmetic terms and its own decision procedure — that pair alone turns the
arithmetic pipeline on. The whole surface, each member with the rule the pack
resolves it by, is the table in `docs/adding_base_bas.md`.
