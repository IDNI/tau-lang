# Adding a Boolean algebra to Tau

A Boolean algebra (BA) is a plugin: one directory holding its value type, its
constant parsing, and a **descriptor** — the single compile-time interface core
uses to reach it. Which BAs a build contains is chosen at configure time with
`-DTAU_BAS=`. Core names no BA, so adding one touches no file outside its own
directory (plus, out-of-tree, a single registration call).

Start by copying `src/boolean_algebras/_template/`, a working two-element BA;
its `README.md` is the short version of this page.

## The pack

The BAs of a build are its *pack*, resolved at configure time:

```bash
./dev preset devel                           # the default pack
./dev preset devel -DTAU_BAS=tau,sbf,bv      # a smaller one
./dev preset devel -DTAU_BAS=sbf,tau         # smallest useful pack
```

Without `-DTAU_BAS` the pack is every BA under `src/boolean_algebras/`: first
the ids `TAU_BAS_DEFAULT_ORDER` in `cmake/tau_bas.cmake` names, in that order,
then any other in id order, less the BAs that do not support the target
(below). A new in-tree BA thus joins the default pack with no edit outside its
directory. An out-of-tree BA joins a pack only when `-DTAU_BAS` names it.

`cmake/tau_bas.cmake` globs `src/boolean_algebras/*/ba.cmake`, resolves the
listed ids, and generates `tau_pack.h` into the build tree:

| the header provides | what for |
|---|---|
| `tau_pack::node_t` | the node type of the configured pack |
| `TAU_PACK_BASE_BAS` | the base BAs, for templates that build `tau_ba<BAs...>` |
| `TAU_PACK_FULL_BAS` | the full variant list, wrapper included; use for `node<...>` |
| `TAU_PACK_HAS_BA_<ID>` | one define per enabled BA, for tests and the pre-instantiation lists only; core never branches on it |

`tau` is a reserved id: the wrapper BA embedding a whole Tau spec. When listed,
the resolver emits `node<tau_ba<base...>, base...>`. Only `tau_ba` implements
`pack`/`unpack`, the tree/value bridge that lets core pull an embedded spec
out of, and back into, a constant — that pair is not part of the generic
descriptor contract below, since every other BA has nothing to bridge.

At runtime the pack answers for itself: `node::ba::types()` returns the
descriptors' `type_name`s in pack order, `type_names()` the same as a
`constexpr std::array<std::string_view, N>`, and `types_joined()` them
comma-joined as a `string_view` over a `constexpr` buffer. A spec annotating a
type the pack does not own is rejected against that list — including a
parameterized one, matched by family name, so `:bv[8]` needs `bv` in the pack.
`tau --version` prints the same list.

## The targets a BA does not support

A manifest may name the dependency-store targets the algebra cannot build
for, with a reason each:

```cmake
set(TAU_BA_UNSUPPORTED_TARGETS wasm32-emscripten)
set(TAU_BA_UNSUPPORTED_REASON_wasm32-emscripten "nondistributable: cvc5 links GMP")
```

The target names are `linux-x86_64`, `linux-arm64`, `darwin-arm64`,
`darwin-x86_64`, `windows-x86_64-mingw`, `windows-x86_64-msvc`,
`windows-arm64-msvc` and `wasm32-emscripten`. When `-DTAU_BAS` is unset, every BA whose
manifest names the current target is dropped from the default pack and its
reason is printed:

```
-- skipping bv on wasm32-emscripten: nondistributable: cvc5 links GMP
```

Naming such a BA in an explicit `-DTAU_BAS=` is a fatal error carrying the same
reason, and so is a manifest naming a target outside the list. The manifest
stays in place, so a target that supports the BA still gets it. `bv` and `hsb` name `wasm32-emscripten` because cvc5 links the host
GMP, so a wasm build is not distributable; `nlang` names `wasm32-emscripten`
because curl has no wasm port.

## What a BA must provide

### The value type

Any type with the Boolean operators (`operator~`, `&`, `|`, `^`), plus
three things generic core requires of every alternative in the constants
variant:

- **equality** — core compares constants directly;
- **comparison with `bool`** — `your_ba == true` must compile, since core
  compares constants against plain truth values. It answers true only when
  that is decided: a value you cannot decide equals neither `true` nor
  `false`, so `!=` is true for both. The operator has no way to say why;
  the descriptor's `is_one` and `is_zero` return a `result` and carry the
  report;
- **`operator<<`** — the tree printer streams whichever alternative a constant
  holds;
- **`std::hash`** — constants live in a hashed variant.

All four are checked by the descriptor concept, so a missing one is reported
with the BA named instead of failing deep inside `std::variant`.

The Boolean operators are total. Each operator returns a value of the
algebra type, never a `result`. This keeps every Boolean expression
composable: an algebra that cannot decide an operator falls back to a
defined value instead. An algebra that must report why a decision failed
reports it through a descriptor member instead, such as `normalize` or
`is_zero`.

### The descriptor

Specialize `ba_descriptor<your_ba, node<PackBAs...>>` in your own header.
`ba_descriptor_complete` in `src/boolean_algebras/ba_descriptor.h` lists the
mandatory members, one `requires` per line, so an omitted member is reported
against the line naming it:

- **identity and classification** — `type_name`, `default_type_priority`,
  `atomless`, `non_aba_omcat`; every algebra takes exactly one row:
  `atomless`, finite (`modular_bits`, in the optional table) or
  `non_aba_omcat`
- **type system** — `matches_type` (by tree), `type_tree`, `owns_type` (by
  id)
- **constants** — `is_one`, `is_zero`, `is_closed` (each returns a
  `result<bool>`, described below), plus `is_syntactic_one`,
  `is_syntactic_zero`, `literal_one`, `literal_zero` (plain `bool` or
  `string`, because these never run a decision procedure)
- **normalization** — `normalize` and `splitter` (the latter, with
  `splitter_one`, unless your algebra is two-element or not atomless with a
  `solve` of its own; see below and the optional table), each returning a
  `result` as described below
- **rewriting** — `simplify_symbol` (plain `tref`), `simplify_term` (returns
  a `result<tref>`, described below)
- **parsing** — `parse`

A BA whose one type is named by `type_name` alone can derive its descriptor
from `ba_descriptor_named<Descriptor, BA, Node>`
(`src/boolean_algebras/ba_descriptor_named.h`), naming the descriptor itself
as `Descriptor`. It supplies `matches_type`, `type_tree` and `owns_type` from
`type_name`, `is_closed` answering `true`, and `bf_constant(value)`, the
value wrapped as a bf constant of the type (for `splitter_one` or
`value_constant`); declare `is_closed` in the descriptor when a constant can
have free symbols. The base declares no optional capability, so deriving
from it changes no `ba_has_*` answer; keep it that way, or every algebra
deriving from it would seem to have the capability. Inside the descriptor
the base is dependent, so bring `bf_constant` in with
`using named = ba_descriptor_named<ba_descriptor, BA, node_t>;` and
`using named::bf_constant;`. A parameterized BA (bv) writes the type members
itself.

Declare `atomless = false` whenever your algebra has an atom, even if it is
infinite. Declare `two_element = true` when every type of it is the
two-element algebra (Bool, the plugin template). Any other algebra that is not
atomless must declare `splitter` and `splitter_one`, unless it decides its
systems with a `solve` of its own (bv): the minterm solver refutes a system of
your type only by splitting its coefficients down to atoms, so a splitter must
give a proper part of every element that is not an atom, and the element
itself for an atom. `ba_descriptor_complete` refuses an algebra that has
neither; a search that still meets an element no splitter parts answers an
error, never "no solution". Core then never distributes a quantifier over several disequations
(`ex x (A && B) == ex x A && ex x B` for negated atoms), a law that holds only
without atoms (`pack_type_is_atomic`). It keeps that law's `F`, which holds in
any Boolean algebra, asks your `omcat_qe` otherwise, and keeps the binder
when neither decides.

Declare `non_aba_omcat = true` only for a theory whose variables denote
points of an ω-categorical structure rather than elements of a Boolean
algebra, its constants being such points too (qlt, str). The type check then
refuses `&`, `|`, `'` and `^` on terms of your type, and replaces a bare `0`
or `1` by the point your `bare_end_point(ba_type, one)` returns, or refuses
it when you return `nullptr` or have no such member. Core then hands every
binder of your type to `omcat_qe` and `omcat_qe_residual`, and keeps the
binder when both decline: no Boolean-algebra law reaches it, since
`ex x (x = c)`, for one, holds only when `c` is a point. `solve` asks your
`omcat_solve_inequality_system` for every system of your type, in every mode,
and both `solve` and the substitution heuristics put a variable of your type
equal to a term only when the term is a point: another variable, or a
constant your `dense_order_compare` orders against itself.
When only `=` and `!=` tell the points apart, declare `fresh_point` instead of
an order (str): the type check then refuses the order comparisons as well,
`solve` refuses `--min` and `--max`, and the data game gives each point the
comparisons name a code of its own.
A comparison your `order_is_total` (below) does not call total is not read
with the laws of a total order: `a >= b` stays `b <= a` rather than
`!(a < b)`, and `a <= a` is left to your hooks.

`is_one`, `is_zero`, `is_closed`, `normalize`, `splitter`, and
`simplify_term` can each run a full decision or rewrite procedure. Each one
can fail. Give each the same
result-carrying shape that `preprocess` uses (see
[Preprocessing](#preprocessing)). On success, the result holds a value. On
failure, the result holds no value, only a report that names the reason. A
BA whose own check cannot fail, such as a plain field comparison, still
returns a result. Wrap the value with `result<bool>{...}`,
`result<your_ba>{...}` or `result<tref>{...}` and add no report.

Every other mandatory member keeps a fixed, non-`result` signature, such
as `type_name`. A BA that meets a failure there cannot return a report,
because the signature has no channel for one. Hand the report to the pending
report of `src/tau_diagnostics.h` instead, on the failure path only, as
`docs/tau_result.md` describes:

```cpp
if (!r.has_value()) return note_pending_failure(std::move(r)), fallback;
```

Assert a whole pack at its first instantiation site:

```cpp
static_assert(assert_pack_descriptors_complete<my_node_t>());
```

That the members exist is checked when they compile; that they *behave* is
checked by `tests/unit/test_ba_conformance.cpp`, which folds over the configured
pack and runs the same battery against every algebra in it — yours included, and
an out-of-tree one too. It exercises the type-system round trips, the literals
and what they parse back to, the predicate implications, and the Boolean laws
over normalized values. Nothing there names an algebra, so joining a pack is all
it takes to be covered.

A BA whose value type is an alias for a type in **another namespace** must put
its free operators there too, not in `idni::tau_lang`. `ba_descriptor_complete`
checks `x == b` from a definition context that precedes your header, so the
operator is reachable only by ADL — and ADL follows the value type's own
namespace. `bv` (an alias for `cvc5::Term`) declares its bool comparisons in
namespace `cvc5` for exactly this reason. A BA defining its own struct, or one
whose alias names a template with an `idni::tau_lang` argument, is unaffected.

### Optional capabilities

Anything beyond the mandatory surface is an **optional capability**: core probes
for it with a named concept (`ba_has_<capability>` in `ba_descriptor.h`) and
never by BA name, so declaring one is how you opt in. Omit any that does not
apply. The folds live in `ba_pack_traits.h` as `pack_*`, except the two that
need solver types, which sit beside their single consumer:
`omcat_solve_inequality_system` (`solver.tmpl.h`) and the comparison hooks
(`hooks_wff.tmpl.h`).

| member | what core asks it for | resolution |
|---|---|---|
| `solve(fm)` | your own decision procedure for a whole formula of your types. Returns a `result` whose value converts to the caller's `optional<solution>`: nullopt when you find no solution, an error when you could not try (an error is never read as "no solution") | owner of the formula's type |
| `solve_extreme(fm, maximum)` | the greatest or least model of `fm`, for `solve --max` and `--min`. Answers as `solve`, with an error when the model found is not known to be extreme. Without it those options read your `solve` model as it comes | owner of the type |
| `can_solve(fm)`, `sat_status(fm)` | whether you can decide `fm`; a *definite* answer as `optional<bool>`, so "unknown" stays distinct from "unsat" | any declarer / first definite answer |
| `preprocess(fm)`, `set_preprocessing(bool)` | a rewriting pass before solving, and its switch. A failure reports the reason (see [Preprocessing](#preprocessing)) | every declarer, chained in pack order, stopping at the first failure |
| `case_split_quantifiers(fm)` | eliminate your quantified variables tested only against constants by a finite case split, before any quantifier block forms | every declarer, chained in pack order |
| `eliminate_definitional_existentials(fm)` | substitute your existentially quantified variables that a total definition in their scope determines and drop the binder, before the case split | every declarer, chained in pack order |
| `widen_arithmetic(fm)` | elaborate your arithmetic atoms to an overflow-free width before solving. Returns a `result<tref>`. A failure reports the reason, the same shape as `preprocess`; a null formula ends the chain | every declarer, chained in pack order, stopping at the first failure |
| `widening_state()` | whether your widening is currently on, for a caller that must key a cache on it (your own construction-time hooks read it too, not just `widen_arithmetic`) | any declarer active |
| `widening_holds_folds()`, `widening_exceeds_type(term)` | while your widening is on and its pass is not running, whether a fold the generic construction hooks would make at the declared width waits for the pass: one whose value depends on the width (`X \| X'`, a complement of a constant, `X ^ 1`), and one exact only when `term` fits its type (`1 \| X`, `X & 0`, `X ^ X`, a comparison with the top). Your pass gives the atoms it leaves at their width the folds that waited (bv declares it) | owner of the term's type |
| `own_width_scope`, `outside_own_width_scope` | two types. While an object of the first lives, every formula is computed at the width of its types and `widen_arithmetic` changes nothing, for work on atoms widened before, such as the elimination of quantifiers. An object of the second sets that aside for a formula of its own, such as a constant of type tau asked about in there | every declarer |
| `formula_is_preprocessable(fm)`, `has_preprocessing_residue(fm)` | whether your pass can still make progress / left a shape closing would make expensive | any declarer |
| `term_is_blasteable(term)` | whether a term with an arithmetic operator can be blasted | owner of the term's type |
| `arith_ops` | that the grammar's arithmetic term operators apply to your type. On a type of modular width n > 0 they compute with unsigned modular semantics: `+ - *` modulo 2ⁿ, unsigned `/ %` and comparisons, logical shifts, a cast to it keeping the value mod 2ⁿ. They compute at the width once an atom is elaborated, and a caller reading raw atoms asks `pack_widening_active()` itself | owner |
| `zero_constant(ba_type)`, `value_constant(ba_type, v)` | the type's default zero, when it is not `bf_f`; a constant holding a plain integer | owner |
| `modular_width(ba_type)`, `modular_bits(ba_type, c)`, `modular_constant(ba_type, bits)` | that the type is a finite Boolean algebra of n atoms, atom i of weight 2ⁱ, so its values are the integers below 2ⁿ with the Boolean operators bitwise (its arithmetic, if any, is that of `arith_ops`), the value of a constant as n binary digits, most significant first, so the digit i from the right tells whether atom i lies below it, and the constant of such digits; 0 / `nullopt` / `nullptr` when not. The width does not depend on widening. `bits_to_words` (`heuristics/modular_word.h`) turns the digits into 64-bit words. The data game then plays such a stream of an `arith_ops` type on its n bits while no widening is active, the Boole normal form folds a disjunction pinning one variable to every value of the type to `T` (dually, a conjunction excluding every value to `F`), and anti-prenexing eliminates a block of the type with its finite method, whose sweep reads each constant through these digits (bv declares it, n its width, and Bool, width 1) | owner |
| `first_value(ba_type)`, `next_value(ba_type, c)` | that the type has finitely many values, listed in a fixed order: the first as a bf constant (nullptr when the type is not listed), and the one after the listed value `c` (nullptr after the last, `nullopt` when `c` is no listed value). Normalization expands a data quantifier of such a type whose scope holds a temporal operator into the conjunction or disjunction of its instances (bool and bv declare it) | owner |
| `decide_closed(form)` | the truth of a closed formula over the type whatever its quantifier prefix, with no quantifier eliminated first, as a `result<std::optional<bool>>`: `nullopt` when undecided, and the result's error when the decision fails for a cause (a refusal, a translation error), which the caller reports. The data game then keeps, as the regions of a game over streams of that one type, the formulas whose quantifiers the normalizer leaves standing, and decides them whole (bv declares it) | owner |
| `decide_closed_linear(form)` | the truth of a closed formula over the type whose arithmetic is linear, by a decision suited to that content; `nullopt` when undecided. Anti-prenexing poses it on a query of its finite method that the method's BDD sweep gives up on (bv declares it) | owner; `decide_closed` when the owner does not declare it |
| `decide_ground(form)` | the truth of a formula without variables, streams or temporal operators whose constants are all of the type, when simplification leaves it standing because its comparisons cannot be decided one at a time; `nullopt` when undecided. Anti-prenexing then asks such a formula of constants alone as a whole at the end of its run and replaces it by `T` or `F` (qlt declares it, for named endpoints) | owner |
| `constant_atoms(c)` | that your constants are Boolean functions of named atoms, and the atoms of the constant `c`, each as a constant of the type, in your canonical order of atoms; `nullopt` for a node that is no constant of yours. A run reads the least value of an uninterpreted constant over these atoms instead of over the constants themselves (sbf declares it) | owner |
| `dense_order_compare(ba_type, a, b)` | that the type's values form a dense linear order without endpoints, read by `=` and the order comparisons, and the order (-1, 0, 1) of two constants, `nullopt` for one that is no point of the order. The data game then codes such streams by the order type of their window (qlt declares it) | owner |
| `fresh_point(ba_type, used)` | that the type has infinitely many values which only `=` and `!=` tell apart, and the least value that is none of the constants `used`, by an order of your choice in which every value has finitely many below it; `nullptr` when one of `used` is no constant of the type. The typed 0 must denote the point given for no constant and the typed 1 the one given for that. The data game codes such streams by which of their values are equal and which are points the comparisons name (str declares it) | owner |
| `term_is_domain_element(ba_type, t)` | that the term `t` denotes a value of the type's variables for every assignment of its free variables, so that `x = t` has a witness. Anti-prenexing then substitutes `t` for `x` and drops the binder only for such a `t`. Absent means every term qualifies, as in any Boolean algebra (qlt declares it: a variable, or an exact constant of one point) | owner; `true` when no BA owns the type or the owner does not declare it |
| `order_is_total(ba_type, a, b)` | that the type's `<` is a total order between the terms `a` and `b`. Core then reads their comparison with the laws of a total order: `a <= b` is `!(b < a)`, `a <= a` holds, and anti-prenexing spells every comparison between them as `<` under at most one `!`. Absent means no, as for the lattice order of a Boolean algebra (bv declares it for any two terms, qlt for two points) | owner; `false` when no BA owns the type or the owner does not declare it |
| `can_host_bool`, `bool_carrier_type()` | that one of your types holds a plain 0/1, and which when that is not your `type_tree()` (bv answers `bv[1]`); a carrier must also declare `value_constant` | ranked by `TAU_BOOL_CARRIERS`, pack order as tie-break, among the carriers the formula decided holds (`formula_bool_carrier_type`); the pack's when it holds none |
| `omcat_qe(var, body)` | decide a quantifier over your own theory, for every value of the other free variables; `nullopt` asks `omcat_qe_residual` (a `non_aba_omcat` type) or falls through to the atomless path | owner |
| `omcat_qe_residual(var, body)` | a quantifier-free formula equivalent to `ex var. body` when its truth depends on the other variables, which `omcat_qe` can only answer as undetermined (qlt turns `ex x (a < x && x < b)` into `a < b`, and `ex x (x > y && x <= {1}:qlt)` into `y < { 1 }:qlt`); `nullptr` keeps the binder | owner |
| `omcat_solve_inequality_system(sys, opts)` | a model of a system over your theory, every one of a `non_aba_omcat` type (qlt answers with one point per variable), as a `result<std::optional<solution>>`: `nullopt` when no model exists, an error when the system cannot be decided | owner |
| `codegen_witness(var, conj)` | a constant that satisfies `conj` as the value of `var`, as a `std::optional<tref>`, for a generated program to hold; `nullopt` when you find none | owner |
| `codegen_constant_text(x)`, `codegen_constant(type_tree, text)` | declare both: how a generated program holds the constant `x`, and how it reads it back. The text belongs to the plugin and names nothing of the running process (no ids). The first returns a `result<std::optional<std::string>>`: `nullopt` when you have no text for the constant, an error when writing one failed; the second a `std::optional` of your type, `nullopt` for a text you did not write. The generator reads every text back and refuses one that gives another constant | the constant's; owner, by type tree |
| `output_always_satisfiable_by_system` | that a system can always meet an output constraint by choosing its output | owner |
| `literal_incomplete(src)` | whether a partly-typed literal is truncated rather than malformed, so the REPL keeps reading | owner, by type tree |
| `constant_form(tree)` | what a constant of the type is, as a phrase that ends the message refusing a text as one ("a number from 0 to 15") | the algebra that has the type, by type tree |
| `print_constant(os, x)`, `hash_constant(x)` | how to render / hash a constant when your own `operator<<` / `std::hash` are not what Tau should use (bv prints SMT-LIB and hashes by creation id). `hash_constant` must return `std::uint64_t`, the same value on every platform, because `std::hash` returns `size_t`. Another return type fails `ba_descriptor_complete` and a `static_assert` in `node::hashit`. On x86_64 Linux `size_t` is `std::uint64_t`, so there a `size_t` result still passes | the constant's own alternative, at the point of use |
| `parse_value(src, t)`, `print_value(os, x)` | how to read a bare stream value (an input written without braces) and how to write an output value, when they differ from `parse` and `print_constant`; the text `print_value` writes must read back as the same value, through `parse_value` (or `parse` when there is none) (bv has no `parse_value`, so a bare `1` given to an input is the number one, and it writes the number one as `{ 1 }`, which is the number one as an input and in a formula, where a bare `1` is all ones) | the owner of the stream type for `parse_value`, the constant's own alternative for `print_value`, at the point of use |
| `declared_options()`, `bind_options(repo)` | your `option_set`, which the pack declares in the repository, and the binding of each option to its field, so the command line, the REPL, the API and `TAU_<TYPE>_<NAME>` write the field (see below). Each option is named `<type_name>-<name>`: the pack checks this in `tau_init()` and stops the program on a wrong name. The tau algebra alone uses the prefix `ba` instead | every declarer, in pack order, stopping at the first failure |
| `set_charvar(bool)` | keep your grammar in step with core's var/charvar mode | every declarer |
| `set_ba_component_factoring(bool)`, `ba_component_factoring_enabled()` | your own component-factoring switch; today only the wrapper declares one | every declarer / any |
| `set_ba_decision_pins(size_t)`, `ba_decision_pins()` | your own cap on the decided rows kept alive across a sweep; today only the wrapper declares one | every declarer / the declarer's, 0 when none |
| `type_param(tree)`, `type_id_for(param)`, `type_tree_for(param)` | declare all three iff your family is parameterised (`bv[8]`); `pack_type_tree` then accepts a parameter for your family and refuses one for every other, and inference defaults an under-specified type (a widthless `:bv`) to your own parameterised type | owner |
| `other_type_names`, `family_name(tree)`, `family_type_tree(name, param)`, `type_id_like(type, param)`, `signed_type_id(param)`, `unsigned_type_id(param)` | declare all iff your values have more than one family of types, read differently as numbers (`int[8]` beside `bv[8]`) | the algebra of the type |
| `ends_order(type)`, `bare_one_refusal(type)`, `print_typed_constant(os, x, type)` | for such a family: whether `0` and `1` are the ends of its order, why a bare `1` is refused at it, and how its constants print | the algebra of the type |
| `bare_one_note(type)` | iff your values are read as numbers and the top, a bare `1`, is not the number one (`bv[8]`): the warning for a `1` written where a number is meant; empty for a type where the two are one value | the algebra of the type |
| `keeps_type(type)`, `cast_guard(term, type)` | for such a family: whether arithmetic over it gives a value of the same type under `overflow off` too, as a rounded result does, and the formula that a term has a value in the type it is cast to (`nullptr` when it always has) | the algebra of the type |
| `lower_readings(fm, all)`, `raise_readings(fm)`, `carrier_view(fm, m)`, `written_view(fm, m)`, `lowers(x)`, `is_lowered_comparison(x)` | for such a family: write its operators over the types the engines read, only those of its terms that read a mode in force when `all` is false, and give them back as written (`heuristics/bv_lowering.h`); which operators it writes otherwise than typed, and whether an order can be a part of one: over finite traces a read outside the trace is decided by the comparison as typed | every BA that declares them |
| `uses_oracle` | deciding a question leaves the process, so comparison-based checks (the conformance laws) skip you; absent means decided here | per BA |
| `splitter(x, kind)`, `splitter_one(tree)` | a proper sub-element of a constant / of the type's one, returned as a `result`; required unless the BA is two-element, or not atomless with a `solve` of its own. A BA that is not atomless gives a proper part of every element that is not an atom, and an atom back. For a BA without them the dispatcher returns the element itself / `nullptr`, so a caller checks `pack_type_is_atomless` or `pack_type_has_splitter` before relying on a proper sub-element | the constant's own alternative / owner |
| `two_element` | every type of the BA is the two-element algebra, so 1 is its one atom and the minterm solver needs no splitter (`pack_type_is_two_element`) | owner |

**Pack order is semantic** wherever the rule above says *first*, *any* or
*chained*: `-DTAU_BAS=a,b` and `-DTAU_BAS=b,a` can differ there. Owner-gated
members never depend on it, and the single-declarer member refuses a second
claimant at compile time so no build resolves it by order.

Declaring both `arith_ops` and `solve` is what makes core instantiate the
arithmetic pipeline (predicate blasting, the arithmetic skip, the theory
solver) for packs containing you; there is nothing else to switch on. The
theory solver hands your `solve` the atoms of a clause whose types you own, all
of them in one formula (a cast lets one variable span two of your types), so
several solving algebras can share a pack.

The type a capability receives is one inference has accepted, so a
parameterised family always carries its parameter: bv never sees a widthless
`bv`. A member with a plain return type (`literal_one`, `literal_zero`,
`value_constant`, `zero_constant`) may take that as a precondition rather than
an error to report; bv asserts it in DEBUG builds and answers its empty value
otherwise. `sat_status` is a probe: its callers read `nullopt` as "not decided
here" and leave the formula to the full pipeline, where `solve` reports what
went wrong.

Every fold's empty case is deliberate. `pack_zero_constant` and
`pack_value_constant` return `nullptr`, `pack_type_has_arith_ops` returns
`false`, and `pack_solve` returns the value `nullopt` (no owner, or an owner
without `solve`), because "no BA owns this type" is an ordinary runtime outcome;
`pack_bool_carrier_type` `static_assert`s, because a pack with nothing to carry
a bit cannot build core at all (`pack_bool_carrier_type_among`, which a
decision narrows it with, answers null for no candidate instead). `pack_order_compare` orders two constants by
their `modular_bits` on a type with `arith_ops` or of width 1, else by
`dense_order_compare`, and returns `nullopt` on any other type: a finite type
without arithmetic is ordered by its lattice, so it is not compared. When writing one, test the capability's concept with
`if constexpr` inside `pack_visit_all` or `pack_owner_apply`: a `?:` in a fold
expression instantiates both arms for every BA, and a `requires`-expression
nested in the fold's lambda crashes gcc 13. The ctest `test_fold_shapes`
(`tests/lint/check_fold_shapes.cmake`) rejects both, and a lambda expression
called in a fold pattern, which crashes clang 17 and 19.

### Options

A BA declares its options as an `option_set` (`utility/options.h` of the
parser) and gives it from `declared_options()`. Each spec has a name, the
owner (your `type_name`), a default, of which the kind follows, and a help
string. The kind is a flag, a count (`size_t`) or a text. Name each option
`<type_name>-<name>` (`bv-blasting`), so every width of a parameterised type
shares one option set. The pack checks the prefix in `tau_init()`, and the
conformance test checks it again.

`bind_options(repo)` binds each option to a field of your own, for example
`inline size_t my_limit = 20;`. The engine reads the field, and every write
goes through the binding: the command line, the REPL `set` command, the API
(`idni::options()`, by name) and the environment, which
`load_env("TAU_")` reads as `TAU_<TYPE>_<NAME>` with dashes as underscores.
The last write wins. Bind each option with `ba_option_hook()`
(`option_codecs.h`), which moves the fingerprint the verdict memos are keyed
on. Give it your own hook when a write must also empty a cache of yours.

A field of another type than the option binds with a codec: a `to_value`
and a `from_value` that reports a bad value. `zero_is_unlimited_codec` keeps
`SIZE_MAX` in a field whose option reads 0 for unlimited. A text option that
takes only some words checks them in its codec, and one that holds a secret
reads back as `set` or `unset` (`nlang-api-key`). The REPL grammar gives a
value letters, digits and `. - _ : /`, optionally in double quotes (a host
name needs them, since a `.` also separates commands).

A switch that gates a preprocessing pass also needs core's master
`preprocessing` switch on: `bv-blasting` is the example. `bv_options.h`,
`qlt_options.h` and `nlang_options.h` show the whole pattern.

### Rewrite hooks

Capabilities answer questions; **hooks rewrite trees**, and they are a separate
mechanism. `ba_descriptor.h` declares

```cpp
template <typename BA, typename Node> struct ba_term_hooks {};
template <typename BA, typename Node> struct ba_wff_hooks {};
```

*defined and empty*, unlike `ba_descriptor` — so specialize neither, one, or
both, in your own `<id>_ba_hooks_ext.tmpl.h` (see `_template/`), included from
your descriptor header. `ba_wff_hooks` takes `wff_lt`, `wff_nlt`, `wff_lteq`,
`wff_nlteq`, `wff_gt`, `wff_ngt`, `wff_gteq`, `wff_ngteq`, `wff_eq`, `wff_neq`;
`ba_term_hooks` takes `term_cast`.

Each returns `nullptr` to decline. **Declining is not the same as having no
hook**: for an ordering operator core asks `pack_ba_type_has_wff_lt_hook`
separately, and when your type owns the operator but you declined, it preserves
the comparison as an atom rather than falling through to the generic Boolean
definition. So return `nullptr` freely for operands you cannot fold — the atom
survives for the solver. `wff_eq` and `wff_neq` differ: every algebra has the
Boolean equation, so when you decline core's own equality rules go on (qlt
uses them to decide `v = 1` for a point variable, since its typed 0 and 1 are
the order's ends rather than points).

A hook keeps a fixed signature too, so it cannot carry a report. A hook
that meets a failure there declines with `nullptr` and names the blocking
contract the same way.

### The manifest

`src/boolean_algebras/<id>/ba.cmake`, three lines and up. It is where the plugin
declares everything it owns — sources, grammar, suites — so no list elsewhere
names your algebra:

```cmake
set(TAU_BA_ID <id>)
set(TAU_BA_TYPE <value type>)
set(TAU_BA_HEADER boolean_algebras/<id>/<id>.h)
# set(TAU_BA_SOURCES boolean_algebras/<id>/<id>.cpp)   # if it has any
# set(TAU_BA_GRAMMAR parser/<id>.tgf)                  # if it parses constants
# set(TAU_BA_LINK_LIBS <target>)                       # if it needs a library
# set(TAU_BA_REQUIRES_PACKAGES <package>)              # found only for packs
                                                       # holding this BA
# set(TAU_BA_TESTS tests/test_<id>.cpp …)              # registered with the BA
```

Paths are relative to the manifest, so a plugin is one directory:
`<id>/parser/<id>.tgf` beside `<id>/tests/`. Dependencies are found and linked
only when the BA is in the pack, its grammar is generated into the build tree
only then, and its suites are registered only then.

A suite of yours that also needs *another* algebra says so, one line per suite:

```cmake
set(TAU_BA_TEST_REQUIRES_test_<id>_mixed bv qlt)
```

Without every named algebra in the pack that suite is skipped with a message,
while your other suites still run. Nothing infers this from the source, so a
requirement hiding in a fixture header or an `#include <cvc5/…>` must be
declared — the exception being external packages, which are read from the
includes.

## Out-of-tree

Keep the directory anywhere and register it before the pack resolves:

```cmake
set(TAU_BA_TEST_REQUIRES_test_<id>_mixed bv)   # as in a manifest
tau_register_ba(<id>
    PATH    /abs/path/to/<id>
    HEADER  <id>.h
    TYPE    <value type>
    GRAMMAR parser/<id>.tgf
    SOURCES <id>.cpp
    TESTS   tests/test_<id>.cpp tests/test_<id>_mixed.cpp
    LINK_LIBS <targets…>
    REQUIRES_PACKAGES <packages…>
    UNSUPPORTED_TARGETS wasm32-emscripten
    UNSUPPORTED_REASON_wasm32-emscripten "the reason")
```

The keys are those of a manifest, and only `PATH`, `HEADER` and `TYPE` are
required. `PATH` is on the include path, and `SOURCES`, `GRAMMAR` and `TESTS`
are relative to it. A suite that needs another algebra says so before the
call, as a manifest does. An id that another BA has, in-tree or out-of-tree,
an unknown key and an unknown target are errors.

Pass that file to the configure as `-DTAU_EXTERNAL_BAS=/abs/path/register.cmake`.
`tests/external_ba/` is a complete working example, built and run in one command
by `scripts/test-external-ba.sh`, which configures from scratch, builds every
suite the pack can run, and checks the algebra against the descriptor contract
before smoke-running the CLI. The Test Release workflow runs it on Linux
x86_64.

## Constants and grammar

`parse` receives the source text of the constant and its type tree. It
returns a `result<constant_with_type>`.

On success, the result holds the parsed constant. On refusal, the result
holds no value, only a report that names the reason.

Add the reason with `r.error(code::parse_error, "the reason")`, then return
`r`. Do not log the same reason too. The BA reports the reason. Core prints
the report.

```cpp
static result<typename node_t::constant_with_type>
parse(const std::string& src, tref)
{
    result<typename node_t::constant_with_type> r;
    if (src != "0" && src != "1") {
        r.error(code::parse_error, "Not a valid my_ba literal: " + src);
        return r;
    }
    return r.with_value(typed_pack_constant<my_ba, PackBAs...>(
        my_ba{ src == "1" }));
}
```

`typed_pack_constant<BA, PackBAs...>(value)`
(`src/boolean_algebras/ba_literal_parse.h`) pairs a value with the type tree
of its descriptor; `ba_type_tree<BA, node>()` and `ba_type_id<BA, node>()`
(`ba_types.h`) give that tree and its id.

A BA with non-trivial literal syntax gets its own `.tgf` grammar under
`parser/`. Build tools compile the grammar ahead of time. `./dev regen`
regenerates it. See `sbf.tgf` or `qint.tgf` for an example. `parse_with`
in `ba_literal_parse.h` runs the generated parser, reports a syntax error
or a tree without the literal's node, and hands the node to your
evaluator; `literal_incomplete_with<Parser>(src)` is the whole body of a
`literal_incomplete` over that grammar. The rationals of qint and qlt are
read by `exact_rational::parse_number` (`exact_rational.h`).

## Preprocessing

`preprocess` is an optional capability. Declare it only when your BA
rewrites a formula before solving, as bv does for predicate blasting.
Omit it otherwise.

`preprocess` receives the whole formula. It returns a `result<tref>`.

On success, the result holds the formula, rewritten or unchanged. On
failure, the result holds no value, only a report that names the reason.

Add the reason with `r.error(code::internal_error, "the reason")`. Return
`r`. Do not log the same reason too. The BA reports the reason. Core
prints the report.

`pack_preprocess` chains every declaring BA's `preprocess`, in pack order.
It stops at the first failure and carries that report forward.

## Dispatch

Core reaches a BA only through its descriptor: `base_ba_dispatcher` folds over
the pack's descriptors, and constant parsing walks them until one owns the type.
There are no hand-written per-pack dispatchers: the one generic dispatcher
serves every pack, default or reduced.
