# Prepared plans for current-only GA1 rules

A GA1 rule is a current-only guarded definition of one fixed-width
bit-vector output. The rule uses current bit-vector inputs, comparisons,
Boolean combinations and conditionals. Each branch must define that same
output. GA1 is a narrow opt-in profile, not a new interpretation of general
Tau. A rule outside the profile is refused, not run by an alternate evaluator.

## Worker protocol

Run `tau ga1` and send one UTF-8 JSON request per line on stdin. This command
is separate from the REPL. It responds with one JSON line per request. The
worker holds only the plans explicitly created or loaded in that worker.
The caller decides what to persist, which plan is committed to each slot,
what state to pass, and when to drop plans.

A build returns a plan and its initial state:

```json
{"call":{"schema":"taubudget/2","op":"get_interpreter","text":"always ( o5[t]:bv[24] = {1}:bv[24] ).","strategy":"dag","format":"packed","cap":100000}}
```

On success the reply holds `outcome`, `post` and
`plan:{format,digest,saved}`. Here `saved` is lowercase hex representing
the original canonical bytes and `digest` is their SHA-256. Persist the
bytes and the expected digest together at the caller. The header records
the format, compiler and execution semantics. The default compiler accepts
LF and CRLF only at whitespace positions; `compiler:"ga1c/1"` selects
the original single-line profile. Both use `taubudget/2` step semantics.

A fresh worker loads saved bytes without reading, parsing or compiling
the source:

```json
{"call":{"schema":"taubudget/2","op":"load","format":"packed","bytes":"<saved>","bind":"<digest>","cap":16386}}
```

For the `varint` binary format the fields are the same. For `tba1` use
`artifact` with the ASCII saved text after decoding it from hex. The
expected `bind` digest comes from the caller's trusted record; it is
not a claim of authorship or authority by the transport. The optional
`compiler` checks the saved header against the caller's expected origin.

Step the held plan with the inputs named in the build output, encoded as
fixed-width lowercase hexadecimal (without a prefix):

```json
{"call":{"schema":"taubudget/2","op":"step","state":{"plan":"<digest>","revision":0,"time":0},"inputs":{},"eval":"lazy","cap":10000}}
```

Only a Completed step advances the returned clock. A failed or unavailable
step returns the caller's pre-state unchanged and does not trigger a load,
source rebuild or solver call. Restore using the committed saved bytes
and retry if the plan is not held. An account's active plan selection and
revision policy are outside this API. Compute receipts are scoped to GA1;
they are not a general engine-wide work meter.

Use `{"save":"<digest>"}` to return held bytes without any step-time state,
and `{"drop":"<digest>"}` to release the worker's ownership of a plan.
Dropping one worker's plan does not affect another worker. A process
exit releases its held plans. Callers that retain a C++ plan handle
elsewhere retain its storage until they also release that handle. No GA1
plan holds engine tree references or solver state. For C++ embed the
pure core and worker through `ga1/worker.h`; make one worker per thread and
serialize its calls.

## Verification

`test_ga1_worker` checks all three formats, fresh-worker restore,
identical step receipts, a wrong binding, release, and restore after drop.
Binary and JSON use the same semantics and keep their distinct digest
identities. Cross-platform interoperability can be checked by producing
the saved bytes on one target, consuming them on the other, and comparing
bytes, digests and step receipts; compiler ABI and native interpreter
state are not encoded in the wire bytes.

## Check the worker against the previous revision

The runtime uses the position in the sorted input table for each read.
A step owns its decoded inputs and borrows literal bytes from the plan.
It copies the selected output before either storage area can be released.
Binary loads decode a packed literal in byte windows. Runs of unit-cost
blocks advance directly to the first unpaid block. A caller requesting
the full trace still receives every event.

From a checkout containing commit `9a4a834ccb0ad3aa67e1e4c3e5e2e120593c4a41`,
run the following with Python 3.9+ and a C++23 compiler.

```sh
CXX=c++ python3 tests/benchmark/ga1_compare.py > /tmp/ga1-pairs.csv
```

The script builds the same driver against each set of headers in a
temporary directory. It first compares 576 complete build, load and step
responses, including plan bytes, receipts and post-states. Each timed row
covers 256 passes over 64 packed DAG plans. Loads use a fresh worker.
Steps use an already held plan and alternate lazy and eager evaluation
across the sample. Timings include the C++ request and reply construction
and exclude text transport, source compilation and fixture construction.
Each width gets eight pairs with alternating order. The reported ratio
is the median of individual elapsed-time ratios. A ratio below 1 means
the new worker took less time. The work column must agree in each pair.

## Restore from a byte store

For a host that already stores canonical bytes, `plan_table::restore`
takes the bytes, their format and a trusted digest. It no longer produces
a hex JSON call to recover those same bytes. The table publishes a plan
only on success. It uses its own `LOAD_CAP` and returns the load outcome.
No global table or reuse across accounts is required.

For a smaller explicit work cap use the pure C++ entry point in
`ga1/plan.h`. Supply the digest from an authenticated account record.
Hashing arbitrary received bytes and trusting that digest would defeat
the binding check.

```cpp
auto r = idni::tau_lang::ga1::load_saved(bytes, "packed", expected_digest, cap);
if (r.prepared) table.keep(r.prepared);
```

An optional fifth argument points to an expected compiler identifier.
Subsequent optional arguments point to a probe and to an event vector.
The result has the same outcome and initial post-state as a bound JSON
load. A failure publishes neither a plan nor a post-state. The caller
must attach the authenticated revision and time for a continuing account.
Restoring bytes does not advance the clock or authorize a state reset.

Both paths charge admission and enforce size and format bounds before
entering the same loader. It charges the scan before hashing, checks
the digest before parsing the header, checks the header before decoding
and charges commit before publishing. The binary formats, work schedule
and worker protocol are unchanged.

### Replay cold loads and steps

With commit `9bd0c4b072901842205682eeea32c0eb7b00acc5` in the checkout
history, run the same driver against the two revisions.

```sh
CXX=c++ python3 tests/benchmark/ga1_compare.py --restore > ga1-restore.csv
```

Each width and format uses 1,024 distinct rules with three 24-bit
thresholds. Signer IDs use 8 or 16 bits, with a 384-bit diagnostic case.
The replay checks serialized outcomes, saved bytes, step replies and
post-states before timing. Each of eight alternating pairs measures eight
passes over the rules. Every operation creates and destroys a fresh plan
table. The `restore` rows start at canonical bytes. The `prebuilt` rows
start with an existing JSON load request. Rows ending in `-step` also
attach a nonzero revision and the account clock and run one eager or lazy
step. The time columns are nanoseconds per operation and the work column
is the total charged across that row.

These measurements exclude persistence, authentication, source compilation
and transport. The worker protocol still uses JSON. Compare the rows for
the interface the caller actually uses.
