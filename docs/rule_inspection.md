# Inspecting a guarded rule without an interpreter

The native Python binding exposes `tau.describe(source)`. For C++ callers,
include `tau_rule_inspection.h` explicitly and call
`idni::tau_lang::describe(source)` with the configured Tau library linked.
The call parses source and resolves types. It does not create an interpreter,
solve the rule, or execute a step. Serialize it with other native Tau operations
in the same process.

```python
import tau

facts = tau.describe("always (o5[t]:bv[24] = i1[t-1]:bv[24]).")
if facts["status"] == "Described":
    assert facts["reads"]["i1"] == {
        "domain": "bv", "width": 24, "deepest_lookback": 1,
    }
    assert facts["writes"]["o5"] == {"domain": "bv", "width": 24}
    assert facts["required_history"] == 1
    assert facts["functional_shape"] == "proved_for_subset"
```

The current profile covers one `always` rule whose leaves assign the same
numbered current bit-vector output. Guards are Boolean combinations of supported
comparisons of numbered input streams and explicitly typed hexadecimal
bit-vector literals. A leaf assigns one such literal or input stream. Inputs
may use `[t]` or literal `[t-k]` offsets. The source envelope is at most 4096
ASCII bytes, and resolved widths must be between 1 and 384. Results carry
native typing diagnostics in `report`.

A successful result describes syntactic source references. It does not report
which inputs the normalized interpreter will request or which streams a caller
allows. Functional shape means each complete, well-typed input environment
determines one output under this profile. It does not guarantee that sufficient
history is available at startup or that a caller will admit the rule.
`Unsupported` has `functional_shape: "unknown"` and no partial read, write, or
history metadata. It does not mean the input rule is nonfunctional.

## Multiline replay

When a source ends in a continuation, inspection can reuse the shaped
tree from the source check for the final parse. The parser still checks
each earlier line. Reuse requires a pending continuation with exactly
the same accumulated bytes and an empty name context. Other cases take
the usual parse path. The normal type checks and diagnostics run in both
cases. No tree or binding is retained across calls.

With the native Python module built and bit vectors enabled, run

```sh
ctest --test-dir /path/to/build -R '^binding-python-test_describe$' --output-on-failure --no-tests=error
```

To compare the same multiline sources across builds, set
`TAU_PYTHON_MODULE_DIR` to the directory containing each build's native
Python module in turn. Use the same test file and this checkout for both
runs. For the previous revision use commit `30badc066afeaeecf5740448fccf5a9db61fe4f7`.

```sh
cd tests/bindings/python
python3 - <<'PY'
from time import perf_counter_ns
from test_describe import issue_spec, verify

for width in (16, 384):
    rules = [issue_spec(i, width).replace(" || ", "\n || ")
             .replace(" ? ", "\n ? ").replace(" : ", "\n : ") for i in range(8)]
    reads = {"i1": (24, 0), **{f"i{j}": (width, 0) for j in (18, 19, 20)}}
    start = perf_counter_ns()
    for source in rules:
        verify(source, reads)
    print(width, len(rules), perf_counter_ns() - start)
PY
```

This checks typed results and includes Python conversion and assertions.
A separate native Linux x86-64 comparison used the `sbf,bv` pack with
Clang 19, the same eight sources per width and eight alternating pairs.
The optimized C++ inspection path took a median 23.2% less time at 16 bits
and 20.4% less at 384 bits in a repeat run (8/8 faster pairs each).
An earlier run under concurrent build load won 5/8 each. The native
comparison matched 155 results including printed diagnostics. The full
Release suite, packaged binding and other platforms have not been
revalidated for this revision.
