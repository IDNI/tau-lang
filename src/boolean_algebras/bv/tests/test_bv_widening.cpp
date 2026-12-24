// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

#include <algorithm>
#include <string>
#include <vector>

#include "boolean_algebras/bv/bv_ba.h"
#include "test_bv_sat_status.h"
#include "boolean_algebras/bv/heuristics/bv_widening.h"
#include "boolean_algebras/bv/heuristics/bv_predicate_blasting.h"

using tau_api = api<node_t>;


// Parses `term` as a bare `bf` (no type inference: variables are left
// untyped and needed_width is given base_w explicitly), with hooks OFF so
// the raw parse shape (e.g. `bf_parenthesis` wrappers) is stable across
// parser regens.
static size_t widths(const std::string& term, size_t base_w, size_t& maxW) {
	auto opts = tau::get_options{
		.parse = { .start = tau::bf },
		.infer_ba_types = false,
		.reget_with_hooks = false
	};
	tref src = tree<node_t>::get(term, opts).value_or(nullptr);
	REQUIRE(src != nullptr);
	maxW = 0;
	return needed_width<node_t>(src, base_w, maxW).value();
}

// Like widths(), but with type inference ON. A `{n}:bv[k]` literal's own
// numeric value/type is only attached to its `ba_constant` node by
// `infer_ba_types` (tau_tree_from_parser.tmpl.h: `bf_cast` is the only node
// special-cased to get its type "for free" straight from the parse tree,
// independent of inference -- an ordinary `ba_constant`'s `typed` suffix is
// just a raw child node until inference folds it into `.get_ba_type()`).
// `widths()` above disables inference so bare variables can stay untyped;
// that leaves any `ba_constant` in the sample without a usable type. Samples
// that read a literal's own value (the `bf_shl` constant-amount case) use
// this helper instead, and must annotate every variable explicitly so
// inference has no untyped bv-only operand to reject.
static size_t widths_typed(const std::string& term, size_t base_w, size_t& maxW) {
	auto opts = tau::get_options{
		.parse = { .start = tau::bf },
		.reget_with_hooks = false
	};
	tref src = tree<node_t>::get(term, opts).value_or(nullptr);
	REQUIRE(src != nullptr);
	maxW = 0;
	return needed_width<node_t>(src, base_w, maxW).value();
}

TEST_SUITE("bv widening - needed_width") {

	TEST_CASE("leaf variable is base width") {
		size_t m; CHECK(widths("x", 8, m) == 8); CHECK(m == 8);
	}
	TEST_CASE("add is max+1")      { size_t m; CHECK(widths("x + y", 8, m) == 9);  CHECK(m == 9);  }
	TEST_CASE("mul is sum")        { size_t m; CHECK(widths("x * y", 8, m) == 16); CHECK(m == 16); }
	TEST_CASE("sub is max")        { size_t m; CHECK(widths("x - y", 8, m) == 8);  }
	TEST_CASE("div/mod keep left") { size_t m; CHECK(widths("(x * y) / z", 8, m) == 16); CHECK(m == 16); }
	TEST_CASE("nested add chain")  { size_t m; CHECK(widths("x + y + z", 8, m) == 10); }
	TEST_CASE("min/max is max of children") { size_t m; CHECK(widths("min(x * y, z)", 8, m) == 16); }
	TEST_CASE("bitwise is max of children (runs at W)") {
		size_t m; CHECK(widths("(x * y) & z", 8, m) == 16);
	}
	TEST_CASE("shr never grows")   { size_t m; CHECK(widths("(x + y) >> z", 8, m) == 9); }
	TEST_CASE("interior maxW survives a shrinking parent") {
		// (x*y) % z has root width 16 = interior max
		size_t m; widths("(x * y) % z", 8, m); CHECK(m == 16);
	}
	TEST_CASE("user cast is a boundary") {
		// ((bv[16]) x) contributes its own target width (16), not x's base_w
		// (8) or the sibling's width -- bv[16] must dominate max(16, 8) + 1
		// = 17. (bv[4] would be masked by the wider sibling: max(4, 8) + 1
		// happens to equal max(8, 8) + 1, so it wouldn't catch an
		// implementation that ignores the cast boundary and just reuses
		// base_w for x.)
		size_t m; CHECK(widths("((bv[16]) x) + y", 8, m) == 17);
	}
	TEST_CASE("constant shift amount adds to the width") {
		size_t m; CHECK(widths_typed("x:bv[8] << { 3 }:bv[8]", 8, m) == 11);
	}
	TEST_CASE("variable shift amount never grows") {
		size_t m; CHECK(widths("x << y", 8, m) == 8);
	}
	TEST_CASE("all-ones shift amount (canonicalized to the top element) still counts") {
		// {255}:bv[8] is bv[8]'s all-ones value, which the construction
		// hooks canonicalize to the TOP ELEMENT node `bf_t`, not a
		// `ba_constant` (test_bv_ba_hooks.cpp: bf("{255}:bv[8]") ==
		// bf("1:bv[8]")). It is a perfectly literal amount all the same --
		// 2^8 - 1 = 255 -- so the bf_shl rule must give l + 255 = 263 and
		// not fall into the "no known growth" branch meant for VARIABLE
		// amounts, which would answer 8 and leave the shift wrapping.
		// Parsed with hooks ON (unlike widths()/widths_typed() above),
		// since it is the hooks that perform the canonicalization at all.
		auto opts = tau::get_options{
			.parse = { .start = tau::bf },
			.reget_with_hooks = true
		};
		tref src = tree<node_t>::get("x:bv[8] << { 255 }:bv[8]", opts).value_or(nullptr);
		REQUIRE(src != nullptr);
		size_t m = 0;
		CHECK(needed_width<node_t>(src, 8, m).value() == 263);
		CHECK(m == 263);
	}
	TEST_CASE("opaque child (capture) propagates as 0") {
		// `$X` parses to a bare `capture` node under `bf` -- opaque to
		// needed_width (default: return 0). The whole bf_add is therefore
		// opaque too and returns 0; maxW is untouched by the opaque side
		// itself (its own recursive call returns before touching maxW) --
		// it still reflects the real sibling `y`'s width (8), since that
		// side is genuinely computed before the operator discovers its
		// other child is opaque and gives up.
		size_t m; CHECK(widths("$X + y", 8, m) == 0); CHECK(m == 8);
	}
	TEST_CASE("max and every bitwise operator are max of children") {
		// Same rule (and the same switch arm) as min and &: none of them
		// can produce more bits than its wider operand, so every one
		// inherits the widened mul's 16 -- and, as the "runs at W" half
		// of the amended D2/D3 rule, none of them clips it back to 8.
		for (const char* t : { "max(x * y, z)", "(x * y) | z", "(x * y) ^ z",
				"(x * y) !& z", "(x * y) !| z", "(x * y) !^ z" }) {
			INFO("term: " << t);
			size_t m; CHECK(widths(t, 8, m) == 16); CHECK(m == 16);
		}
	}
	TEST_CASE("complement runs at its operand's width") {
		// bf_neg's rule is `w = l`: (x*y)' is 16 wide, not 8 -- the
		// amended D3 rule behind the README's complement-at-W caveat. A
		// bare complement stays at the base width.
		size_t m; CHECK(widths("(x * y)'", 8, m) == 16); CHECK(m == 16);
		CHECK(widths("x'", 8, m) == 8); CHECK(m == 8);
	}
	TEST_CASE("opaque right operand propagates as 0 too") {
		// The mirror of the `$X + y` case above: both operands are
		// computed before the operator gives up, so maxW still records
		// y's 8 whichever side the opaque subterm is on.
		size_t m; CHECK(widths("y + $X", 8, m) == 0); CHECK(m == 8);
		CHECK(widths("y * $X", 8, m) == 0); CHECK(m == 8);
	}
	TEST_CASE("an opaque operand on either side makes every binary operator opaque") {
		// Each binary case short-circuits on `l == 0 || r == 0`; drive both
		// arms for every operator the width table lists (the add/mul/min
		// cases above only exercise the left arm).
		size_t m;
		for (const char* op : { "+", "-", "*", "/", "%", "&", "|", "^",
				"!&", "!|", "!^", "<<", ">>" }) {
			const std::string opaque_left  = std::string("$X ") + op + " y";
			const std::string opaque_right = std::string("x ") + op + " $X";
			INFO(opaque_left);  CHECK(widths(opaque_left,  8, m) == 0);
			INFO(opaque_right); CHECK(widths(opaque_right, 8, m) == 0);
		}
		CHECK(widths("min($X, y)", 8, m) == 0);
		CHECK(widths("min(x, $X)", 8, m) == 0);
		CHECK(widths("max($X, y)", 8, m) == 0);
		CHECK(widths("max(x, $X)", 8, m) == 0);
		CHECK(widths("$X'", 8, m) == 0);
	}
	TEST_CASE("opaque child under a parenthesis propagates as 0") {
		// bf_parenthesis is transparent to opacity as well as to width:
		// an opaque inner term makes the wrapper, and everything above
		// it, opaque.
		size_t m; CHECK(widths("($X + y) * z", 8, m) == 0);
	}
	TEST_CASE("opaque reference (bf_ref) propagates as 0") {
		// A definition reference is opaque until nso_rr_apply expands it
		// (the "defs probe" end-to-end case shows the expanded body IS
		// widened); the raw ref itself must make the atom be skipped.
		size_t m; CHECK(widths("f(x) + y", 8, m) == 0);
	}
	// No "cast to a non-bv type" case: the grammar's cast is spelled
	// "(bv[" num "])" (parser/tau.tgf, bf_cast), so a bf_cast node always
	// carries a bv-family target and needed_width's non-bv-cast guard is
	// purely defensive -- "(sbf) x" does not parse as a cast at all.
	TEST_CASE("user cast hides its operand from maxW") {
		// The cast is a boundary in BOTH directions: its operand's own
		// width (x*y would be 16) is never consulted, so maxW is the
		// surrounding computation's 17 = max(16, 8) + 1, unaffected by
		// anything inside the cast ...
		size_t m; CHECK(widths("((bv[16]) (x * y)) + y", 8, m) == 17);
		CHECK(m == 17);
		// ... and a cast narrower than base_w is trusted at face value.
		CHECK(widths("((bv[4]) (x * y)) + y", 8, m) == 9);
		CHECK(m == 9);
	}
	TEST_CASE("untyped shift amounts never grow") {
		// widths() parses with inference off, so {3} is an untyped
		// ba_constant and `1` an untyped bf_t: neither carries a width to
		// read its value at, so both take the "no known growth" branch.
		size_t m; CHECK(widths("x << {3}", 8, m) == 8);
		CHECK(widths("x << 1", 8, m) == 8);
	}
	TEST_CASE("zero shift amount (the bottom element) never grows") {
		// {0}:bv[8] is canonicalized to bf_f; hooks are off here so
		// term_shl's `X << 0 ::= X` fold does not remove the shift first.
		size_t m; CHECK(widths_typed("x:bv[8] << { 0 }:bv[8]", 8, m) == 8);
	}
	TEST_CASE("all-ones shift amount at 64 bits needs every width") {
		// bv[64]'s all-ones value is bf_t typed bv[64]; 64 + 2^64 - 1 bits
		// is past size_t, so the width saturates at SIZE_MAX, past every
		// cap, rather than wrapping around to a small one.
		auto opts = tau::get_options{
			.parse = { .start = tau::bf },
			.reget_with_hooks = true
		};
		tref src = tree<node_t>::get(
			"x:bv[64] << { 18446744073709551615 }:bv[64]", opts).value_or(nullptr);
		REQUIRE(src != nullptr);
		size_t m = 0;
		CHECK(needed_width<node_t>(src, 64, m).value() == SIZE_MAX);
		CHECK(m == SIZE_MAX);
	}
	TEST_CASE("shift amount too large for size_t needs every width") {
		// 2^70 as a bv[128] literal: the width saturates at SIZE_MAX.
		size_t m;
		CHECK(widths_typed(
			"x:bv[128] << { 1180591620717411303424 }:bv[128]", 128, m)
			== SIZE_MAX);
		CHECK(m == SIZE_MAX);
	}
	TEST_CASE("an amount just below 2^64 saturates the width") {
		// 2^64 - 2 fits size_t, but 64 + 2^64 - 2 does not.
		size_t m;
		CHECK(widths_typed(
			"x:bv[64] << { 18446744073709551614 }:bv[64]", 64, m)
			== SIZE_MAX);
		CHECK(m == SIZE_MAX);
	}
	TEST_CASE("maxW survives a discarded (non-kept) branch") {
		// bf_mod keeps only the left operand's width (8), discarding the
		// right operand (y * z, width 16) from the return value -- but
		// maxW must still record that peak.
		size_t m; CHECK(widths("x % (y * z)", 8, m) == 8); CHECK(m == 16);
	}
}

// ---------------------------------------------------------------------------
// widen_term / widen_atom
// ---------------------------------------------------------------------------

namespace {

// Finds the (unique, for these samples) node of nonterminal `nt` -- e.g. the
// bf_eq/bf_lteq/... node itself, not the enclosing wff wrapper `build_bf_eq`
// (etc.) puts around it. This is exactly the tref widen_atom expects.
tref find_atom(tref src, node_t::type nt) {
	tref a = tree<node_t>::get(src).find_top(is<node_t>(nt));
	REQUIRE(a != nullptr);
	return a;
}

// Collects the target width (get_bv_width of its own ba_type) of every
// bf_cast descendant (self included) of `t`, in pre-order.
void collect_cast_widths(tref t, std::vector<size_t>& out) {
	const auto& n = tree<node_t>::get(t);
	if (n.is(tau::bf_cast)) out.push_back(get_bv_width<node_t>(n.get_ba_type()).value());
	for (tref ch : n.get_children()) collect_cast_widths(ch, out);
}

// @p fm with each variable of @p values (written with its type, "x:bv[8]")
// replaced by its constant ("{ 5 }:bv[8]"), the way the interpreter and the
// data game replace a stream by its value. No variable is left afterwards.
tref with_values(tref fm,
	std::initializer_list<std::pair<const char*, const char*>> values)
{
	subtree_map<node_t, tref> m;
	for (const auto& [var, value] : values)
		m[parse_bf_or_fail(var)] = parse_bf_or_fail(value);
	tref ground = rewriter::replace<node_t>(fm, m);
	REQUIRE(ground != nullptr);
	INFO("with values: " << tree<node_t>::get(ground).to_str());
	REQUIRE(tree<node_t>::get(ground).find_top(is<node_t>(tau::variable))
		== nullptr);
	return ground;
}

// Sets bv_max_width for the lifetime of the enclosing scope and restores
// whatever value it had before, even on a REQUIRE-failure stack unwind --
// mirrors bv_widening_scope in test_bv_ba_hooks.cpp (see the memory note on
// RAII guards for these globals).
struct bv_max_width_scope {
	size_t prev;
	explicit bv_max_width_scope(size_t w) : prev(bv_max_width) {
		bv_max_width = w;
	}
	~bv_max_width_scope() { bv_max_width = prev; }
};

// Sets bv_widening for the lifetime of the enclosing scope and restores
// whatever value it had before, even on a REQUIRE-failure stack unwind.
// Local copy of the RAII guard in test_bv_ba_hooks.cpp -- widen_atom's own
// tests never needed it (widen_atom doesn't consult the flag itself; only
// widen_bv_arithmetic does), but the whole-formula pass tests below do.
struct bv_widening_scope {
	bool prev;
	bv_widening_scope() : prev(bv_widening) { bv_widening = true; }
	~bv_widening_scope() { bv_widening = prev; }
};

// Structural check for the "truncating assignment" atom shape (widen_atom
// step 4, exactly-one-bare-storage-side): exactly one side of `w` must be
// the untouched bare variable, structurally identical (subtree_equals --
// NOT raw tref ==, see the first assignment-truncation test's long comment
// for why: rebuilding a parent with one sibling replaced changes the
// untouched child's own hash-consed tref in this codebase's
// left-child/right-sibling storage, even though nothing about the child
// itself changed) to `bare_ref`; found position-agnostically since neither
// rule nor test should assume which side stays bare. The other side must
// be a single outer bf_cast to `base_w`. Checks the atom's own type resets
// to `base_w` too (auto-propagated from the untouched bare side).
void check_truncating_assignment_shape(tref w, tref bare_ref, size_t base_w) {
	const auto& wn = tree<node_t>::get(w);
	INFO("elaborated atom: " << wn.to_str());
	const bool child0_is_var =
		tree<node_t>::get(wn.child(0))[0].value.nt == tau::variable;
	const bool child1_is_var =
		tree<node_t>::get(wn.child(1))[0].value.nt == tau::variable;
	REQUIRE(child0_is_var != child1_is_var); // exactly one bare side
	tref bare_side = child0_is_var ? wn.child(0) : wn.child(1);
	tref cast_side = child0_is_var ? wn.child(1) : wn.child(0);
	CHECK(tree<node_t>::subtree_equals(bare_side, bare_ref)); // untouched

	const auto& rhs_op = tree<node_t>::get(cast_side)[0];
	CHECK(rhs_op.value.nt == tau::bf_cast);
	CHECK(get_bv_width<node_t>(rhs_op.get_ba_type()).value() == base_w);
	CHECK(wn.get_ba_type() == bv_type_id<node_t>(base_w));
}

} // namespace

TEST_SUITE("bv widening - atom elaboration shapes") {

	TEST_CASE("comparison: both sides extended, no truncation") {
		// x*y <= z at bv[8]: needed W = 16 (mul: 8+8; z stays bare at 8).
		// Comparisons never truncate: expect casts to bv[16] on x, y and z,
		// the mul node itself typed bv[16], and the whole atom typed
		// bv[16] too (no reset back to base_w -- see the idempotency case
		// below for why that only happens for the truncating-assignment
		// shape).
		tref src = parse_wff_or_fail("x:bv[8] * y <= z");
		tref atom = find_atom(src, tau::bf_lteq);
		tref w = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != atom);

		CHECK(tree<node_t>::get(w).get_ba_type()
			== bv_type_id<node_t>(16));
		tref mulnode = tree<node_t>::get(w).find_top(is<node_t>(tau::bf_mul));
		REQUIRE(mulnode != nullptr);
		CHECK(get_bv_width<node_t>(tree<node_t>::get(mulnode).get_ba_type()).value()
			== 16);

		std::vector<size_t> widths_found;
		collect_cast_widths(w, widths_found);
		CHECK(widths_found.size() == 3); // x, y, z each wrapped once
		for (size_t cw : widths_found) CHECK(cw == 16);

		CHECK(tree<node_t>::get(w).to_str().find("(bv[16])")
			!= std::string::npos);
	}

	TEST_CASE("assignment truncation: o = min(x*y, k)") {
		// o:bv[8] = min(x*y, {200}): needed W = 16 (mul: 8+8; min keeps
		// max(16, 8) = 16). o is bare storage -- untouched; the RHS is
		// elaborated at 16 and wrapped in one truncating (bv[8]) cast.
		// Exact elaborated shape (pinned):
		//   o = (bv[8]) min((bv[16]) x * (bv[16]) y, {200})
		// {200} is NOT printed with a "(bv[16])" cast prefix: it is a
		// compile-time-constant operand, and the construction-time
		// term_cast hook folds "(bv[16]) {200}" directly into a plain
		// ba_constant re-typed to bv[16] (numeric value unchanged by
		// zero-extension) rather than leaving a literal bf_cast wrapper
		// node around it -- so only x and y (genuine variables, which
		// cannot be constant-folded) keep a visible upcast.
		tref src = parse_wff_or_fail("o:bv[8] = min(x * y, {200})");
		tref atom = find_atom(src, tau::bf_eq);
		tref o_side = tree<node_t>::get(atom).child(0);
		tref w = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != atom);

		const auto& wn = tree<node_t>::get(w);
		INFO("elaborated atom: " << wn.to_str());

		// Exactly one side must be the untouched bare variable o
		// (structurally identical to o_side); the other must be the
		// outer truncating (bv[8]) cast. Checked position-agnostically
		// (rather than assuming o stays at child(0)) so a genuine
		// reordering elsewhere in the pipeline can't produce a false
		// failure here.
		//
		// Structural (subtree_equals), not raw tref (==): confirmed via
		// a controller run that the elaborated shape is exactly right
		// (o = (bv[8]) min(((bv[16]) x*(bv[16]) y), { 200 }:bv[16])) but
		// o_side, captured from `atom` before widen_atom ran, is not
		// pointer-identical to the untouched `o` found inside `w` even
		// though both are semantically "the same o" -- tree<node>'s
		// hash-consing normally guarantees pointer identity for
		// structurally-equal nodes, but apparently doesn't here.
		// subtree_equals is the codebase's own answer to exactly this:
		// compare by structure, not by address.
		const bool child0_is_var =
			tree<node_t>::get(wn.child(0))[0].value.nt == tau::variable;
		const bool child1_is_var =
			tree<node_t>::get(wn.child(1))[0].value.nt == tau::variable;
		REQUIRE(child0_is_var != child1_is_var); // exactly one bare side
		tref bare_side = child0_is_var ? wn.child(0) : wn.child(1);
		tref cast_side = child0_is_var ? wn.child(1) : wn.child(0);
		CHECK(tree<node_t>::subtree_equals(bare_side, o_side)); // untouched

		const auto& rhs_op = tree<node_t>::get(cast_side)[0];
		CHECK(rhs_op.value.nt == tau::bf_cast);
		CHECK(get_bv_width<node_t>(rhs_op.get_ba_type()).value() == 8);
		// the atom itself resets to bv[8] (base_w), via auto-propagation
		// from the untouched, still-bv[8] bare side
		CHECK(wn.get_ba_type() == bv_type_id<node_t>(8));

		std::vector<size_t> widths_found;
		collect_cast_widths(w, widths_found);
		// 1 truncating cast (bv[8]) + 2 leaf upcasts (x, y at bv[16]).
		// {200} is NOT wrapped in a persisting bf_cast: term_cast's
		// construction-time hook folds a cast of a constant into a
		// directly re-typed bv[16] ba_constant (the same constant-folding
		// this module's Trap 1 documents), so it never shows up as a
		// bf_cast node here.
		CHECK(widths_found.size() == 3);
		CHECK(std::count(widths_found.begin(), widths_found.end(), 8) == 1);
		CHECK(std::count(widths_found.begin(), widths_found.end(), 16) == 2);

		std::string printed = wn.to_str();
		CHECK(printed.find("(bv[8])") != std::string::npos);
		CHECK(printed.find("(bv[16])") != std::string::npos);
	}

	TEST_CASE("both-compound equality: exact, no truncating cast") {
		// x*y = z*k at bv[8]: neither side is bare storage, so the
		// truncating-assignment rule never applies even though the atom
		// is a bf_eq -- both sides are extended exactly, like a comparison.
		tref src = parse_wff_or_fail("x:bv[8] * y = z * k");
		tref atom = find_atom(src, tau::bf_eq);
		tref w = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != atom);
		CHECK(tree<node_t>::get(w).get_ba_type() == bv_type_id<node_t>(16));

		std::vector<size_t> widths_found;
		collect_cast_widths(w, widths_found);
		CHECK(widths_found.size() == 4); // x, y, z, k each wrapped once
		for (size_t cw : widths_found) CHECK(cw == 16); // never 8: no truncation
	}

	TEST_CASE("no arithmetic atom: returned unchanged (same tref)") {
		// x = y, both bare: needed W == base_w (8) on both sides, so there
		// is nothing to elaborate -- widen_atom must be a strict no-op,
		// returning the identical tref (not just an equal-shaped rebuild).
		tref src = parse_wff_or_fail("x:bv[8] = y");
		tref atom = find_atom(src, tau::bf_eq);
		CHECK(widen_atom<node_t>(atom).value_or(nullptr) == atom);
	}

	TEST_CASE("cap exceeded returns nullptr") {
		// Intentionally triggers widen_atom's LOG_ERROR (D4 cap message,
		// "bv-widening: required width exceeds the widest bitvector type") --
		// that log line in the test-run output is expected noise from
		// this exact case, not a defect.
		bv_max_width_scope cap(12); // x*y at bv[8] needs 16 > 12
		tref src = parse_wff_or_fail("o:bv[8] = min(x * y, z)");
		tref atom = find_atom(src, tau::bf_eq);
		CHECK(widen_atom<node_t>(atom).value_or(nullptr) == nullptr);
	}

	// The cap is the widest bitvector type and the option bv-max-width,
	// retired, no longer lowers it: the product that needs 1600 bits, over
	// the old default of 1024, is elaborated, and only one that needs more
	// than 65535 is refused.
	TEST_CASE("the cap is the widest bitvector type") {
		CHECK(bv_max_width_default == bv_type_max_width);
		CHECK(bv_width_cap() == bv_type_max_width);
		tref fits = parse_wff_or_fail("o:bv[800] = min(x * y, z)");
		CHECK(widen_atom<node_t>(find_atom(fits, tau::bf_eq))
			.value_or(nullptr) != nullptr);
		tref past = parse_wff_or_fail("o:bv[40000] = min(x * y, z)");
		CHECK(widen_atom<node_t>(find_atom(past, tau::bf_eq))
			.value_or(nullptr) == nullptr);
	}

	// Same D4 cap violation, driven through the descriptor member
	// (ba_descriptor<bv, node_t>::widen_arithmetic) rather than the lower
	// widen_bv_arithmetic/widen_atom helpers: pins that the cap violation's
	// reason survives as far as the mandatory-fold entry point, not just a
	// null tref.
	TEST_CASE("cap exceeded through the descriptor carries a report") {
		bv_widening_scope widen;
		bv_max_width_scope cap(12); // x*y at bv[8] needs 16 > 12
		tref fm = parse_wff_or_fail("o:bv[8] = min(x * y, z)");
		REQUIRE(fm != nullptr);

		result<tref> widened = ba_descriptor<bv, node_t>::widen_arithmetic(fm);

		CHECK_FALSE(widened.has_value());
		CHECK(widened.has_error());
		std::ostringstream oss;
		widened.print(oss);
		CHECK(oss.str().find("exceeds") != std::string::npos);
	}

	TEST_CASE("idempotent (assignment shape): widen_atom(widen_atom(a)) == widen_atom(a)") {
		// Uses the truncating-assignment shape: needed_width on the
		// rebuilt RHS sees only the outer (bv[8]) cast (a boundary, per
		// the cast rule) and never descends into the wide internals, so
		// the second call recomputes W == base_w == 8 and is a no-op --
		// see the doc comment on widen_atom for why this specifically
		// relies on the truncating cast resetting the atom's own type
		// (rather than the is_side_saturated_at guard, which never
		// matches this shape at all -- the untouched bare side always
		// fails it).
		tref src = parse_wff_or_fail("o:bv[8] = min(x * y, {200})");
		tref atom = find_atom(src, tau::bf_eq);
		tref w1 = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w1 != nullptr);
		CHECK(w1 != atom); // sanity: the first call did real work
		tref w2 = widen_atom<node_t>(w1).value_or(nullptr);
		REQUIRE(w2 != nullptr);
		CHECK(w2 == w1);
	}

	TEST_CASE("idempotent (extend-all shape): widen_atom(widen_atom(a)) == widen_atom(a)") {
		// Regression test for a Critical review finding: comparisons (and
		// bf_interval, and both-compound equality) never truncate, so
		// nothing resets the atom's own type back to base_w the way the
		// assignment shape's outer cast does -- re-running needed_width
		// naively on an already-widened "x*y <= z" would see two
		// already-(bv[16])-cast mul operands and recompute 16+16=32,
		// inflating W without bound on every re-application. The pipeline calls
		// this pass inside normalize_non_temp, which runs every step, so
		// this MUST be a true no-op, not just "eventually settles" or
		// "hits the cap". The is_side_saturated_at guard is what makes
		// this hold: on the second call it recognizes every side is
		// already uniformly bv[16] and returns w1 immediately, before
		// needed_width ever runs again.
		tref src = parse_wff_or_fail("x:bv[8] * y <= z");
		tref atom = find_atom(src, tau::bf_lteq);
		tref w1 = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w1 != nullptr);
		CHECK(w1 != atom); // sanity: the first call did real work
		CHECK(tree<node_t>::get(w1).get_ba_type() == bv_type_id<node_t>(16));
		tref w2 = widen_atom<node_t>(w1).value_or(nullptr);
		REQUIRE(w2 != nullptr);
		CHECK(w2 == w1);
		// Three, then four, applications: confirm it truly saturates
		// rather than merely surviving one extra round.
		tref w3 = widen_atom<node_t>(w2).value_or(nullptr);
		REQUIRE(w3 != nullptr);
		CHECK(w3 == w1);
	}

	TEST_CASE("idempotent (extend-all shape, folded constant leaf): x*y <= {200}") {
		// Regression test for the Critical finding of the whole-branch
		// review. The case above keeps every leaf under a surviving
		// (bv[16]) cast only because all three of x, y, z are variables.
		// A CONSTANT leaf keeps no cast: bv_term_cast
		// (bv_ba_hooks.tmpl.h:862-941) folds any cast of a ba_constant /
		// bf_t / bf_f into a bare, retyped constant at construction time,
		// so the widened atom here is
		//     mul((bv[16]) x, (bv[16]) y) <= {200}:bv[16]
		// with nothing but a plain bv[16] constant on the right. The
		// pre-fix guard returned false for every bare leaf, so that side
		// was never "saturated", needed_width re-ran at base_w = 16, and
		// the bf_mul rule recomputed 16 + 16 = 32 -- one escalation step
		// per re-entry (16 -> 32 -> 64 -> ... -> the D4 cap, whose
		// conservative fallback then flips answers), and re-entry is
		// routine: normalize_non_temp runs inside is_tau_formula_sat,
		// solve() and the fixpoint loops. The ba_type checks are the sharp
		// end of this test: under the bug w2 comes back typed bv[32].
		tref src = parse_wff_or_fail("x:bv[8] * y <= {200}");
		tref atom = find_atom(src, tau::bf_lteq);
		tref w1 = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w1 != nullptr);
		CHECK(w1 != atom); // sanity: the first call did real work
		CHECK(tree<node_t>::get(w1).get_ba_type() == bv_type_id<node_t>(16));
		tref w2 = widen_atom<node_t>(w1).value_or(nullptr);
		REQUIRE(w2 != nullptr);
		CHECK(w2 == w1);
		CHECK(tree<node_t>::get(w2).get_ba_type() == bv_type_id<node_t>(16));
		tref w3 = widen_atom<node_t>(w2).value_or(nullptr);
		REQUIRE(w3 != nullptr);
		CHECK(w3 == w1);
	}

	TEST_CASE("idempotent (extend-all shape, shl with a constant amount)") {
		// Same Critical finding, second shape: x:bv[8] << {3} <= z widens
		// to W = 11 (the bf_shl rule, l + the literal amount), and the
		// shift AMOUNT is exactly the kind of folded constant leaf
		// described above -- ({3}:bv[11], its cast folded away). This one
		// does not double on re-entry, it creeps: needed_width re-run at
		// base_w = 11 recomputes 11 + 3 = 14, then 17, 20, ... adding the
		// amount again on every re-application, so it drifts through a
		// long series of subtly different widths (each with different
		// W-dependent semantics) before any cap notices.
		tref src = parse_wff_or_fail("x:bv[8] << {3} <= z");
		tref atom = find_atom(src, tau::bf_lteq);
		tref w1 = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w1 != nullptr);
		CHECK(w1 != atom); // sanity: the first call did real work
		CHECK(tree<node_t>::get(w1).get_ba_type() == bv_type_id<node_t>(11));
		tref w2 = widen_atom<node_t>(w1).value_or(nullptr);
		REQUIRE(w2 != nullptr);
		CHECK(w2 == w1);
		CHECK(tree<node_t>::get(w2).get_ba_type() == bv_type_id<node_t>(11));
		tref w3 = widen_atom<node_t>(w2).value_or(nullptr);
		REQUIRE(w3 != nullptr);
		CHECK(w3 == w1);
	}

	TEST_CASE("saturation guard does not fire on same-width user casts") {
		// The false-positive direction of the idempotency guard, pinned.
		// ((bv[8]) x) * ((bv[8]) y) <= {200}:bv[8] is uniformly typed
		// bv[8] -- every operator bv[8], both cast boundaries declared
		// bv[8], the constant leaf bv[8] -- so leaf-and-operator
		// saturation alone would call it "already widened" and skip it,
		// silently leaving the product modular at 8 bits. It is NOT this
		// pass's output, though: widen_term only ever emits a (bv[W]) cast
		// over something strictly narrower than W, and each of these casts
		// wraps an operand of its own width. Requiring one such widening
		// cast before accepting saturation is what keeps this atom (and a
		// cast-free one like {16}*{16} <= {10}, covered by the end-to-end
		// suite below) widenable: W = 8 + 8 = 16 here, exactly as without
		// the user casts.
		tref src = parse_wff_or_fail(
			"((bv[8]) x:bv[8]) * ((bv[8]) y:bv[8]) <= {200}:bv[8]");
		tref atom = find_atom(src, tau::bf_lteq);
		tref w = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != atom);
		CHECK(tree<node_t>::get(w).get_ba_type() == bv_type_id<node_t>(16));
		// ... and the result of THAT is a fixed point, as always.
		tref w2 = widen_atom<node_t>(w).value_or(nullptr);
		REQUIRE(w2 != nullptr);
		CHECK(w2 == w);
	}

	// A side whose value depends on the width of its atom -- it shifts by
	// a variable amount, or subtracts -- is put under one cast to that
	// width by the pass: a cast is a boundary, so the width chosen stays
	// when the variables are later replaced by values and the formula is
	// normalized again.
	TEST_CASE("a shift by a variable amount is pinned at the atom's width") {
		bv_widening_scope widen;
		// W == base_w: nothing to widen, the side still gets its cast
		tref src = parse_wff_or_fail("x:bv[8] << y <= z");
		tref atom = find_atom(src, tau::bf_lteq);
		// widen_atom itself has nothing to do
		CHECK(widen_atom<node_t>(atom).value_or(nullptr) == atom);
		tref out = widen_bv_arithmetic<node_t>(src).value_or(nullptr);
		REQUIRE(out != nullptr);
		CHECK(out != src);
		const auto& w = tree<node_t>::get(find_atom(out, tau::bf_lteq));
		INFO("elaborated atom: " << w.to_str());
		CHECK(w.get_ba_type() == bv_type_id<node_t>(8));
		const auto& pinned = tree<node_t>::get(w.child(0))[0];
		REQUIRE(pinned.value.nt == tau::bf_cast);
		CHECK(get_bv_width<node_t>(pinned.get_ba_type()).value() == 8);
		// the shift under it is the one that was written
		CHECK(tree<node_t>::subtree_equals(pinned.child(0),
			tree<node_t>::get(atom).child(0)));
		// the other side has nothing that wraps, and is left as it is
		CHECK(tree<node_t>::get(w.child(1))[0].value.nt == tau::variable);
		// a second pass leaves the formula alone
		CHECK(widen_bv_arithmetic<node_t>(out).value_or(nullptr) == out);
	}

	TEST_CASE("a shift by a variable amount under a sum is pinned at W") {
		bv_widening_scope widen;
		tref src = parse_wff_or_fail("(x:bv[8] << y) + z <= k");
		tref out = widen_bv_arithmetic<node_t>(src).value_or(nullptr);
		REQUIRE(out != nullptr);
		const auto& w = tree<node_t>::get(find_atom(out, tau::bf_lteq));
		INFO("elaborated atom: " << w.to_str());
		CHECK(w.get_ba_type() == bv_type_id<node_t>(9));
		// the whole side, sum included: the sum can wrap at W above a
		// shift that did
		const auto& pinned = tree<node_t>::get(w.child(0))[0];
		REQUIRE(pinned.value.nt == tau::bf_cast);
		CHECK(get_bv_width<node_t>(pinned.get_ba_type()).value() == 9);
		const auto& sum = tree<node_t>::get(pinned.child(0))[0];
		CHECK(sum.value.nt == tau::bf_add);
		CHECK(sum.get_ba_type() == bv_type_id<node_t>(9));
		CHECK(widen_bv_arithmetic<node_t>(out).value_or(nullptr) == out);
	}

	TEST_CASE("a shift by a variable amount beside a bare variable is pinned by one cast") {
		bv_widening_scope widen;
		tref src = parse_wff_or_fail("o:bv[8] = x << y");
		tref out = widen_bv_arithmetic<node_t>(src).value_or(nullptr);
		REQUIRE(out != nullptr);
		CHECK(out != src);
		const auto& w = tree<node_t>::get(find_atom(out, tau::bf_eq));
		INFO("elaborated atom: " << w.to_str());
		// one side is the bare variable, the other one cast to 8 bits
		// over the shift
		const bool var0 =
			tree<node_t>::get(w.child(0))[0].value.nt == tau::variable;
		const auto& pinned = tree<node_t>::get(w.child(var0 ? 1 : 0))[0];
		CHECK(tree<node_t>::get(w.child(var0 ? 0 : 1))[0].value.nt
			== tau::variable);
		REQUIRE(pinned.value.nt == tau::bf_cast);
		CHECK(get_bv_width<node_t>(pinned.get_ba_type()).value() == 8);
		CHECK(tree<node_t>::get(pinned.child(0))[0].value.nt == tau::bf_shl);
		CHECK(widen_bv_arithmetic<node_t>(out).value_or(nullptr) == out);
	}

	TEST_CASE("a subtraction under an operator that grows is pinned at W") {
		bv_widening_scope widen;
		tref src = parse_wff_or_fail("(x:bv[8] - y) + z <= k");
		tref out = widen_bv_arithmetic<node_t>(src).value_or(nullptr);
		REQUIRE(out != nullptr);
		const auto& w = tree<node_t>::get(find_atom(out, tau::bf_lteq));
		INFO("elaborated atom: " << w.to_str());
		const auto& pinned = tree<node_t>::get(w.child(0))[0];
		REQUIRE(pinned.value.nt == tau::bf_cast);
		CHECK(get_bv_width<node_t>(pinned.get_ba_type()).value() == 9);
		CHECK(tree<node_t>::get(pinned.child(0))[0].value.nt == tau::bf_add);
		// the side without a subtraction gets its leaf cast only
		const auto& other = tree<node_t>::get(w.child(1))[0];
		REQUIRE(other.value.nt == tau::bf_cast);
		CHECK(tree<node_t>::get(other.child(0))[0].value.nt == tau::variable);
		CHECK(widen_bv_arithmetic<node_t>(out).value_or(nullptr) == out);
	}

	TEST_CASE("what is exact, or cannot grow, is not pinned") {
		bv_widening_scope widen;
		// a subtraction with nothing growing around it: W == base_w
		tref src = parse_wff_or_fail("x:bv[8] - y <= z");
		CHECK(widen_bv_arithmetic<node_t>(src).value_or(nullptr) == src);
		// a shift by a literal is exact: widened, no cast around the side
		src = parse_wff_or_fail("x:bv[8] << { 3 }:bv[8] <= z");
		tref out = widen_bv_arithmetic<node_t>(src).value_or(nullptr);
		REQUIRE(out != nullptr);
		CHECK(tree<node_t>::get(tree<node_t>::get(
			find_atom(out, tau::bf_lteq)).child(0))[0].value.nt == tau::bf_shl);
		// so is a sum: one cast per leaf, none around the side
		src = parse_wff_or_fail("x:bv[8] + y <= z");
		out = widen_bv_arithmetic<node_t>(src).value_or(nullptr);
		REQUIRE(out != nullptr);
		CHECK(tree<node_t>::get(tree<node_t>::get(
			find_atom(out, tau::bf_lteq)).child(0))[0].value.nt == tau::bf_add);
		// a shift under a cast keeps its own width already
		src = parse_wff_or_fail("(bv[8]) (x:bv[8] << y:bv[8]) <= z:bv[8]");
		CHECK(widen_bv_arithmetic<node_t>(src).value_or(nullptr) == src);
		// an atom the pass does not see through is left as written (no
		// type inference: a capture takes no type, see "opaque side")
		src = tree<node_t>::get("(((bv[8]) x) << $X) + ((bv[8]) y) <= z",
			tau::get_options{ .parse = { .start = tau::wff },
				.infer_ba_types = false }).value_or(nullptr);
		REQUIRE(src != nullptr);
		REQUIRE(is_bv_type_family<node_t>(tree<node_t>::get(
			find_atom(src, tau::bf_lteq)).get_ba_type()));
		CHECK(widen_bv_arithmetic<node_t>(src).value_or(nullptr) == src);
		// with widening off the pass does nothing at all
		bv_widening = false;
		src = parse_wff_or_fail("x:bv[8] << y <= z");
		CHECK(widen_bv_arithmetic<node_t>(src).value_or(nullptr) == src);
		bv_widening = true;
	}

	// A written amount too large for size_t is a literal too, whose exact
	// shift needs a width past every cap. When no side depends on the
	// width it runs at, the amount moves down to the gap that keeps the
	// comparison (bv_move_shift_levels): G = 65 bits of x, y and z, plus
	// the most summands on a side, plus 2. A difference, which wraps at
	// the width the amount sets, keeps the cap error.
	TEST_CASE("a shift by a literal past size_t moves down") {
		bv_widening_scope widen;
		tref src = parse_wff_or_fail(
			"x:bv[65] << { 18446744073709551616 }:bv[65] <= z");
		auto out = widen_atom<node_t>(find_atom(src, tau::bf_lteq));
		REQUIRE(out.has_value());
		INFO("elaborated atom: " << tree<node_t>::get(out.value()).to_str());
		// x << 68 at 65 + 68 bits
		CHECK(tree<node_t>::get(out.value()).get_ba_type()
			== bv_type_id<node_t>(133));
		CHECK(widen_bv_arithmetic<node_t>(src).has_value());
		src = parse_wff_or_fail(
			"(x:bv[65] << { 18446744073709551616 }:bv[65]) + y <= z");
		auto sum = widen_atom<node_t>(find_atom(src, tau::bf_lteq));
		REQUIRE(sum.has_value());
		// x << 69, plus y, at 65 + 69 + 1 bits
		CHECK(tree<node_t>::get(sum.value()).get_ba_type()
			== bv_type_id<node_t>(135));
		src = parse_wff_or_fail(
			"(x:bv[65] << { 18446744073709551616 }:bv[65]) - y <= z");
		auto refused = widen_bv_arithmetic<node_t>(src);
		CHECK(refused.has_error());
		CHECK(!refused.has_value());
	}

	// A cast the user writes is not a width the pass chose. Every leaf of
	// these atoms is a cast to the atom's width over a narrower operand,
	// the shape of an atom the pass has widened. But the sum of two
	// three-bit values needs four bits, at which the shift by a variable
	// amount then runs, and the product of two three-bit values six: the
	// atoms are widened, not taken as widened (and the shift pinned at
	// three bits).
	TEST_CASE("user casts at the atom's width are not its chosen width") {
		bv_widening_scope widen;
		tref src = parse_wff_or_fail("((bv[3]) y:bv[1] + (bv[3]) y:bv[1])"
			" = (((bv[3]) x:bv[2]) << (bv[3]) x:bv[2])");
		tref wide = widen_atom<node_t>(find_atom(src, tau::bf_eq))
			.value_or(nullptr);
		REQUIRE(wide != nullptr);
		INFO("elaborated atom: " << tree<node_t>::get(wide).to_str());
		CHECK(tree<node_t>::get(wide).get_ba_type() == bv_type_id<node_t>(4));
		tref out = widen_bv_arithmetic<node_t>(src).value_or(nullptr);
		REQUIRE(out != nullptr);
		CHECK(tree<node_t>::get(find_atom(out, tau::bf_eq)).get_ba_type()
			== bv_type_id<node_t>(4));
		CHECK(widen_bv_arithmetic<node_t>(out).value_or(nullptr) == out);

		src = parse_wff_or_fail(
			"(bv[3]) y:bv[2] * (bv[3]) y:bv[2] = { 1 }:bv[3]");
		wide = widen_atom<node_t>(find_atom(src, tau::bf_eq)).value_or(nullptr);
		REQUIRE(wide != nullptr);
		CHECK(tree<node_t>::get(wide).get_ba_type() == bv_type_id<node_t>(6));
	}

	// What the user pinned stays as written: a shift under a cast the user
	// wrote runs at the cast's width, and an atom whose width holds every
	// value of its sides exactly needs no widening.
	TEST_CASE("user casts that hold every value exactly are left as written") {
		bv_widening_scope widen;
		tref src = parse_wff_or_fail("((bv[3]) y:bv[1] + (bv[3]) y:bv[1])"
			" = (bv[3]) (((bv[3]) x:bv[2]) << (bv[3]) x:bv[2])");
		CHECK(widen_bv_arithmetic<node_t>(src).value_or(nullptr) == src);
		src = parse_wff_or_fail(
			"(bv[16]) x:bv[8] * (bv[16]) y:bv[8] <= { 200 }:bv[16]");
		CHECK(widen_bv_arithmetic<node_t>(src).value_or(nullptr) == src);
	}

	TEST_CASE("bf_interval: all three sides extended together") {
		// With hooks on, the wff hook widens the three sides of an
		// interval together (this branch of widen_atom) and then splits it
		// into wff_and(bf_lteq, bf_lteq); the interval survives past
		// construction as a literal 3-child node only when hooks are off,
		// when it is over the cap, or when a side calls a definition. Here
		// it is built with hooks off and widened directly.
		auto opts = tau::get_options{
			.parse = { .start = tau::wff },
			.reget_with_hooks = false
		};
		tref src = tree<node_t>::get("x <= y:bv[8] * z <= k", opts).value_or(nullptr);
		REQUIRE(src != nullptr);
		tref atom = find_atom(src, tau::bf_interval);
		tref w = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != atom);
		CHECK(tree<node_t>::get(w).is(tau::bf_interval));
		CHECK(tree<node_t>::get(w).children_size() == 3);

		std::vector<size_t> widths_found;
		collect_cast_widths(w, widths_found);
		CHECK(widths_found.size() == 4); // x, y, z, k each wrapped once
		for (size_t cw : widths_found) CHECK(cw == 16);
	}

	TEST_CASE("assignment truncation, bare side on the right: min(x*y, k) = o") {
		// Same rule as "assignment truncation" above, but the bare storage
		// side is written on the RIGHT this time (min(x*y,{200}) = o,
		// rather than o = min(x*y,{200})) -- is_bare_storage_side is
		// checked on both sides independently and the truncating cast is
		// placed on whichever side is NOT bare, so orientation must not
		// matter. check_truncating_assignment_shape finds the bare side
		// position-agnostically, so this pins that guarantee explicitly.
		tref src = parse_wff_or_fail("min(x * y, {200}) = o:bv[8]");
		tref atom = find_atom(src, tau::bf_eq);
		tref o_side = tree<node_t>::get(atom).child(1); // o is written second
		tref w = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != atom);
		check_truncating_assignment_shape(w, o_side, 8);

		std::vector<size_t> widths_found;
		collect_cast_widths(w, widths_found);
		CHECK(widths_found.size() == 3); // x, y at bv[16] + 1 truncating bv[8]
		CHECK(std::count(widths_found.begin(), widths_found.end(), 8) == 1);
		CHECK(std::count(widths_found.begin(), widths_found.end(), 16) == 2);
	}

	TEST_CASE("assignment truncation, bf_neq: o != min(x*y, k)") {
		// Same rule, bf_neq instead of bf_eq -- widen_atom's step-4 guard
		// checks `nt == bf_eq || nt == bf_neq` explicitly; this pins that
		// bf_neq is not accidentally left out, and that the rebuilt atom
		// keeps its own nt (bf_neq, not silently turned into bf_eq).
		tref src = parse_wff_or_fail("o:bv[8] != min(x * y, {200})");
		tref atom = find_atom(src, tau::bf_neq);
		tref o_side = tree<node_t>::get(atom).child(0);
		tref w = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != atom);
		CHECK(tree<node_t>::get(w).is(tau::bf_neq)); // nt preserved
		check_truncating_assignment_shape(w, o_side, 8);
	}

	TEST_CASE("shl atom: constant shift amount is upcast, value preserved") {
		// x:bv[8] << {3} <= z, a comparison (extend-all shape): needed
		// W = 11 (bf_shl: l=8, +3 for the literal amount). Both the
		// shifted operand AND the (constant) shift amount must end up at
		// bv[11] -- the amount is "upcast to W like any leaf" per the
		// design (D2/D3 amendment): its VALUE (3) is unchanged by
		// zero-extension, only its declared width grows.
		tref src = parse_wff_or_fail("x:bv[8] << {3} <= z");
		tref atom = find_atom(src, tau::bf_lteq);
		tref w = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != atom);
		CHECK(tree<node_t>::get(w).get_ba_type() == bv_type_id<node_t>(11));

		tref shl_node = tree<node_t>::get(w).find_top(is<node_t>(tau::bf_shl));
		REQUIRE(shl_node != nullptr);
		const auto& shl = tree<node_t>::get(shl_node);
		CHECK(get_bv_width<node_t>(shl.get_ba_type()).value() == 11);

		// The shifted operand (x) is cast to bv[11].
		const auto& x_op = tree<node_t>::get(shl.child(0))[0];
		CHECK(x_op.value.nt == tau::bf_cast);
		CHECK(get_bv_width<node_t>(x_op.get_ba_type()).value() == 11);

		// The shift amount: find the ba_constant wherever it ended up --
		// either still wrapped in a literal bf_cast (if not folded) or
		// directly re-typed (if term_cast's constant-folding hook folded
		// it away, as it did for {200} in the assignment-truncation
		// tests above) -- either way its VALUE must still read "3".
		tref amt_const = tree<node_t>::get(shl.child(1))
			.find_top(is<node_t>(tau::ba_constant));
		REQUIRE(amt_const != nullptr);
		const auto& amt = tree<node_t>::get(amt_const);
		CHECK(get_bv_width<node_t>(amt.get_ba_type()).value() == 11);
		CHECK(std::get<bv>(amt.get_ba_constant()).getBitVectorValue(10) == "3");
	}

	TEST_CASE("div atom: both operands widened, not just the dividend") {
		// x*y/z <= k: `*`/`/`/`%` are same-precedence and left-associative
		// in this grammar (parser/tau.tgf:107-109, the right operand of
		// each is explicitly excluded from being a bare bf_mul/bf_div/
		// bf_mod, forcing left grouping) so this parses as (x*y)/z with no
		// parens needed. Needed W = 16 (bf_div keeps only the dividend's
		// width for the RESULT -- max(x*y)=16 -- but widen_term has no
		// per-operator exceptions: it widens EVERY child uniformly, so
		// the divisor z must also end up cast to bv[16] even though
		// needed_width's own formula never used its width in computing W.
		// This is the "both operands at W" property from the amended
		// D2/D3 rule (ALL operators run at W).
		tref src = parse_wff_or_fail("x:bv[8] * y / z <= k");
		tref atom = find_atom(src, tau::bf_lteq);
		tref w = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != atom);
		CHECK(tree<node_t>::get(w).get_ba_type() == bv_type_id<node_t>(16));

		tref div_node = tree<node_t>::get(w).find_top(is<node_t>(tau::bf_div));
		REQUIRE(div_node != nullptr);
		const auto& div = tree<node_t>::get(div_node);
		CHECK(get_bv_width<node_t>(div.get_ba_type()).value() == 16);
		// dividend (x*y): a bf_mul somewhere in this side, retyped bv[16]
		// (found via find_top rather than assumed at a fixed depth, so a
		// transparent bf_parenthesis wrapper, if any survives, can't
		// break this check).
		tref mul_node = tree<node_t>::get(div.child(0))
			.find_top(is<node_t>(tau::bf_mul));
		REQUIRE(mul_node != nullptr);
		CHECK(get_bv_width<node_t>(tree<node_t>::get(mul_node).get_ba_type()).value()
			== 16);
		// divisor z: a leaf, so widening it means wrapping it in a cast
		const auto& divisor_op = tree<node_t>::get(div.child(1))[0];
		CHECK(divisor_op.value.nt == tau::bf_cast);
		CHECK(get_bv_width<node_t>(divisor_op.get_ba_type()).value() == 16);
	}

	TEST_CASE("opaque side: returned unchanged (same tref)") {
		// ((bv[8]) x) + $X <= z, parsed WITHOUT type inference
		// (infer_ba_types = false): with inference ON, a Debug-only
		// consistency check in tau_tree_from_parser.tmpl.h ("Check that
		// all term nodes have been typed") DBG-aborts, because a capture
		// ($X) is never assigned a type by inference at all -- it is not
		// in the "typeable" node-kind set inference collects
		// (ba_types_inference.tmpl.h's get_typeable_type_ids_by_type only
		// ever looks at ref/variable/ba_constant/bf_t/bf_f) -- so it is
		// left untyped post-inference, which that Debug check treats as a
		// bug. The needed_width "$X + y" test sidesteps the same
		// check the same way (.infer_ba_types = false); with inference
		// off, the check does not run at all, for anything.
		//
		// Turning inference off means bare `x`/`z` stay untyped too (only
		// a ba_constant's or a bf_cast's OWN `[ typed ]` suffix is folded
		// "for free" straight from the parse tree, independent of
		// inference -- see bv_widening.h's needed_width doc comment and
		// the "user cast is a boundary" needed_width test above), so an
		// explicit `(bv[8])` cast on x is what gives this atom a
		// bv-family type at all: construction-time auto-propagation
		// (tree<node>::get's get_type, tied to hooks, not to inference)
		// picks up bv[8] from the cast, all the way up through the
		// bf_add and the bf_lteq atom itself.
		//
		// $X itself is opaque to needed_width (bv_widening.h's doc
		// comment lists capture alongside bf_ref as the canonical opaque
		// examples) -- the whole bf_add side is therefore opaque too, and
		// widen_atom must skip the atom entirely rather than partially
		// elaborate it. (This also exercises is_side_saturated_at's own
		// opaque-node guard on the way there: without it, checking
		// whether the bf_add side is "already saturated" would call
		// get_bv_width on $X's ba_type 0 and report a type_error too.)
		auto opts = tau::get_options{
			.parse = { .start = tau::wff },
			.infer_ba_types = false
		};
		tref src = tree<node_t>::get("((bv[8]) x) + $X <= z", opts).value_or(nullptr);
		REQUIRE(src != nullptr);
		tref atom = find_atom(src, tau::bf_lteq);
		// Sanity: confirm the premise (a genuinely bv-family atom) before
		// asserting on the opaque-side behavior it's meant to exercise.
		REQUIRE(is_bv_type_family<node_t>(tree<node_t>::get(atom).get_ba_type()));
		CHECK(widen_atom<node_t>(atom).value_or(nullptr) == atom);
	}

	TEST_CASE("widen_term: W == base_w is the identity (same tref)") {
		tref src = parse_wff_or_fail("x:bv[8] * y <= z");
		tref atom = find_atom(src, tau::bf_lteq);
		tref side = tree<node_t>::get(atom).child(0);
		CHECK(widen_term<node_t>(side, 8, 8) == side);
	}

	TEST_CASE("widen_term: a variable leaf becomes one (bv[W]) cast over the untouched leaf") {
		tref src = parse_wff_or_fail("x:bv[8] = y");
		tref atom = find_atom(src, tau::bf_eq);
		tref side = tree<node_t>::get(atom).child(0);
		tref w = widen_term<node_t>(side, 8, 16);
		REQUIRE(w != nullptr);
		const auto& op = tree<node_t>::get(w)[0];
		CHECK(op.value.nt == tau::bf_cast);
		CHECK(get_bv_width<node_t>(op.get_ba_type()).value() == 16);
		CHECK(tree<node_t>::subtree_equals(op.child(0), side));
	}

	TEST_CASE("widen_term: a user cast is wrapped whole, its operand untouched") {
		// (bv[8]) x:bv[4], widened to 16: the pass's own outer (bv[16])
		// cast goes AROUND the user's (bv[8]) cast -- both survive,
		// nested -- and x:bv[4] underneath is not touched.
		tref src = parse_wff_or_fail("((bv[8]) x:bv[4]) = y:bv[8]");
		tref atom = find_atom(src, tau::bf_eq);
		const auto& a = tree<node_t>::get(atom);
		tref cast_side =
			tree<node_t>::get(a.child(0))[0].value.nt == tau::bf_cast
				? a.child(0) : a.child(1);
		REQUIRE(tree<node_t>::get(cast_side)[0].value.nt == tau::bf_cast);
		tref w = widen_term<node_t>(cast_side, 8, 16);
		REQUIRE(w != nullptr);
		std::vector<size_t> widths_found;
		collect_cast_widths(w, widths_found);
		CHECK(widths_found == std::vector<size_t>{ 16, 8 }); // outer, inner
		tref inner = tree<node_t>::get(w)[0].child(0);
		CHECK(tree<node_t>::subtree_equals(inner, cast_side));
	}

	TEST_CASE("every comparison operator takes the extend-all rule") {
		// The cases above only ever spell `<=`. Each of the other seven
		// comparison spellings is its own nt in widen_bv_arithmetic's atom
		// set, and some are rewritten to another member of that set by the
		// construction hooks (`>` becomes `!<=` with swapped sides, for
		// one): whatever nt the parsed atom ends up carrying, widen_atom
		// must keep it, extend every side to bv[16], truncate nothing, and
		// produce a fixed point.
		auto is_cmp = [](tref n) {
			return is<node_t>(n, { tau::bf_lt, tau::bf_nlt, tau::bf_lteq,
				tau::bf_nlteq, tau::bf_gt, tau::bf_ngt, tau::bf_gteq,
				tau::bf_ngteq });
		};
		for (const char* op : { "<", ">", "<=", ">=", "!<", "!>", "!<=", "!>=" }) {
			const std::string s = std::string("x:bv[8] * y ") + op + " z";
			INFO("atom: " << s);
			tref src = parse_wff_or_fail(s);
			INFO("parsed: " << tree<node_t>::get(src).to_str());
			tref atom = tree<node_t>::get(src).find_top(is_cmp);
			REQUIRE(atom != nullptr);
			const auto nt = tree<node_t>::get(atom).get_type();
			tref w = widen_atom<node_t>(atom).value_or(nullptr);
			REQUIRE(w != nullptr);
			CHECK(w != atom);
			CHECK(tree<node_t>::get(w).get_type() == nt);
			CHECK(tree<node_t>::get(w).get_ba_type()
				== bv_type_id<node_t>(16));
			std::vector<size_t> widths_found;
			collect_cast_widths(w, widths_found);
			CHECK(widths_found.size() == 3);
			for (size_t cw : widths_found) CHECK(cw == 16);
			CHECK(widen_atom<node_t>(w).value_or(nullptr) == w);
		}
	}

	TEST_CASE("both-compound inequality: x*y != z*k is exact, no truncation") {
		tref src = parse_wff_or_fail("x:bv[8] * y != z * k");
		tref atom = find_atom(src, tau::bf_neq);
		tref w = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != atom);
		CHECK(tree<node_t>::get(w).is(tau::bf_neq)); // nt preserved
		CHECK(tree<node_t>::get(w).get_ba_type() == bv_type_id<node_t>(16));
		std::vector<size_t> widths_found;
		collect_cast_widths(w, widths_found);
		CHECK(widths_found.size() == 4); // x, y, z, k each wrapped once
		for (size_t cw : widths_found) CHECK(cw == 16);
	}

	TEST_CASE("compound against a constant: extend-all, not assignment") {
		// x*y = {200}: a constant side is not bare storage, so this is an
		// exact equality at W = 16 -- the constant is retyped bv[16] (its
		// cast folds, see the assignment-truncation case) and the product
		// is never cut back to 8 bits.
		tref src = parse_wff_or_fail("x:bv[8] * y = { 200 }:bv[8]");
		tref atom = find_atom(src, tau::bf_eq);
		tref w = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != atom);
		CHECK(tree<node_t>::get(w).get_ba_type() == bv_type_id<node_t>(16));
		std::vector<size_t> widths_found;
		collect_cast_widths(w, widths_found);
		CHECK(widths_found.size() == 2); // x and y only: the constant folded
		for (size_t cw : widths_found) CHECK(cw == 16);
		tref c = tree<node_t>::get(w).find_top(is<node_t>(tau::ba_constant));
		REQUIRE(c != nullptr);
		CHECK(get_bv_width<node_t>(tree<node_t>::get(c).get_ba_type()).value() == 16);
	}

	TEST_CASE("assignment truncation with an io_var as the bare side") {
		// o1[t] = i1[t] * i2[t]: an io_var parses into `variable` like any
		// other name (parser/tau.tgf:149), so the stream is bare storage
		// and the product is truncated back to its 8 bits.
		tref src = parse_wff_or_fail("o1[t]:bv[8] = i1[t] * i2[t]");
		tref atom = find_atom(src, tau::bf_eq);
		const auto& a = tree<node_t>::get(atom);
		tref bare = tree<node_t>::get(a.child(0))[0].value.nt == tau::variable
			? a.child(0) : a.child(1);
		REQUIRE(tree<node_t>::get(bare).find_top(is<node_t>(tau::io_var)) != nullptr);
		tref w = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != atom);
		check_truncating_assignment_shape(w, bare, 8);
	}

	TEST_CASE("assignment truncation with an uninterpreted constant as the bare side") {
		tref src = parse_wff_or_fail("<:c>:bv[8] = x * y");
		tref atom = find_atom(src, tau::bf_eq);
		const auto& a = tree<node_t>::get(atom);
		tref bare = tree<node_t>::get(a.child(0))[0].value.nt == tau::variable
			? a.child(0) : a.child(1);
		REQUIRE(tree<node_t>::get(bare).find_top(is<node_t>(tau::uconst_name)) != nullptr);
		tref w = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != atom);
		check_truncating_assignment_shape(w, bare, 8);
	}

	TEST_CASE("parenthesised bare side still counts as storage") {
		// (o) = x*y, hooks OFF so nothing but the parser itself decides
		// whether the parentheses around o survive as a bf_parenthesis
		// node (the parser inlines the wrapper around a bare variable, so
		// in practice o arrives as a plain `variable`; is_bare_storage_side
		// looks through the wrapper either way). Whichever shape the
		// parser hands over, this is the truncating-assignment shape with
		// the o side untouched.
		auto opts = tau::get_options{
			.parse = { .start = tau::wff },
			.reget_with_hooks = false
		};
		tref src = tree<node_t>::get("(o:bv[8]) = x * y", opts).value_or(nullptr);
		REQUIRE(src != nullptr);
		tref atom = find_atom(src, tau::bf_eq);
		const auto& a = tree<node_t>::get(atom);
		auto is_o_side = [](tref side) {
			const auto nt = tree<node_t>::get(side)[0].value.nt;
			return nt == tau::variable || nt == tau::bf_parenthesis;
		};
		REQUIRE(is_o_side(a.child(0)) != is_o_side(a.child(1)));
		const size_t o_i = is_o_side(a.child(0)) ? 0 : 1;
		tref w = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != atom);
		const auto& wn = tree<node_t>::get(w);
		INFO("elaborated atom: " << wn.to_str());
		CHECK(tree<node_t>::subtree_equals(wn.child(o_i), a.child(o_i))); // untouched
		const auto& rhs_op = tree<node_t>::get(wn.child(1 - o_i))[0];
		CHECK(rhs_op.value.nt == tau::bf_cast);
		CHECK(get_bv_width<node_t>(rhs_op.get_ba_type()).value() == 8);
		std::vector<size_t> widths_found;
		collect_cast_widths(w, widths_found);
		CHECK(std::count(widths_found.begin(), widths_found.end(), 16) == 2);
		CHECK(std::count(widths_found.begin(), widths_found.end(), 8) == 1);
	}

	TEST_CASE("a cast side is not bare storage: exact equality, no truncation") {
		// (bv[8]) p:bv[4] = q:bv[8] * r: per the design a user cast is an
		// independent sub-computation boundary, not the storage target, so
		// the assignment rule does not apply -- both sides are extended to
		// 16 and equated exactly. The widened tree carries the pass's
		// (bv[16]) cast around the user's (bv[8]) one, plus q's and r's.
		tref src = parse_wff_or_fail("((bv[8]) p:bv[4]) = q:bv[8] * r");
		tref atom = find_atom(src, tau::bf_eq);
		tref w = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != atom);
		CHECK(tree<node_t>::get(w).get_ba_type() == bv_type_id<node_t>(16));
		std::vector<size_t> widths_found;
		collect_cast_widths(w, widths_found);
		CHECK(widths_found.size() == 4);
		CHECK(std::count(widths_found.begin(), widths_found.end(), 16) == 3);
		CHECK(std::count(widths_found.begin(), widths_found.end(), 8) == 1);
		CHECK(widen_atom<node_t>(w).value_or(nullptr) == w); // fixed point
	}

	TEST_CASE("a narrower user cast inside an atom: widened, then a fixed point") {
		// ((bv[4]) x:bv[8]) + y:bv[4] <= z at bv[4]: the cast contributes
		// 4, the add max(4, 4) + 1 = 5. On the first call the cast is at
		// the atom's own width but wraps a WIDER operand (8 > 4), so it is
		// not a widening cast and the guard correctly reports "not
		// saturated"; after widening, the pass's (bv[5]) cast around it is
		// one (4 < 5), so the second call is a no-op.
		tref src = parse_wff_or_fail("((bv[4]) x:bv[8]) + y:bv[4] <= z");
		tref atom = find_atom(src, tau::bf_lteq);
		tref w1 = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w1 != nullptr);
		CHECK(w1 != atom);
		CHECK(tree<node_t>::get(w1).get_ba_type() == bv_type_id<node_t>(5));
		std::vector<size_t> widths_found;
		collect_cast_widths(w1, widths_found);
		CHECK(std::count(widths_found.begin(), widths_found.end(), 5) == 3);
		CHECK(std::count(widths_found.begin(), widths_found.end(), 4) == 1);
		CHECK(widen_atom<node_t>(w1).value_or(nullptr) == w1);
	}

	TEST_CASE("arithmetic over int keeps its width") {
		// 7 + 1 is -8 over four bits, here as without the mode
		for (const char* fm : { "x:int[4] + { 1 } = { -8 }",
			"x:int[4] * y = { 1 }", "x:int[4] << { 1 } = y + { 1 }",
			"x:int[4] + y <= { 1 }" })
		{
			CAPTURE( fm );
			tref src = parse_wff_or_fail(fm);
			tref atom = tree<node_t>::get(src).find_top(is<node_t>({
				tau::bf_eq, tau::bf_lteq }));
			REQUIRE( atom != nullptr );
			tref w = widen_atom<node_t>(atom).value_or(nullptr);
			REQUIRE( w != nullptr );
			CHECK( tree<node_t>::get(w).get_ba_type()
				== tree<node_t>::get(atom).get_ba_type() );
			std::vector<size_t> widths_found;
			collect_cast_widths(w, widths_found);
			CHECK( std::ranges::count_if(widths_found, [](size_t n) {
				return n > 4; }) == 0 );
		}
	}

	TEST_CASE("a value cast from int enters a sum as any cast does") {
		// (bv[4]) x:int[2] copies the top bit of x with operators of their
		// own; the sum around it needs a fifth bit, and they do not.
		tref src = parse_wff_or_fail("((bv[4]) x:int[2]) + y:bv[4] <= z");
		tref atom = find_atom(src, tau::bf_lteq);
		tref w1 = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE( w1 != nullptr );
		CHECK( tree<node_t>::get(w1).get_ba_type() == bv_type_id<node_t>(5) );
		std::vector<size_t> widths_found;
		collect_cast_widths(w1, widths_found);
		// the value of x, y and z
		CHECK( std::count(widths_found.begin(), widths_found.end(), 5) == 3 );
		CHECK( widen_atom<node_t>(w1).value_or(nullptr) == w1 );
	}

	TEST_CASE("documented residual: a hand-written canonical widened atom is a fixed point") {
		// ((bv[16]) x:bv[8]) * ((bv[16]) y:bv[8]) <= {200}:bv[16] is, node
		// for node, what the pass itself emits for x*y <= {200} at bv[8].
		// Nothing in the tree records who built a cast, so the guard MUST
		// accept it as already widened (see is_side_saturated_at's
		// comment): W stays 16 rather than escalating to 32.
		tref src = parse_wff_or_fail(
			"((bv[16]) x:bv[8]) * ((bv[16]) y:bv[8]) <= { 200 }:bv[16]");
		tref atom = find_atom(src, tau::bf_lteq);
		CHECK(widen_atom<node_t>(atom).value_or(nullptr) == atom);
	}

	TEST_CASE("not bv-family: returned unchanged (same tref)") {
		// Plain x = y with no bv annotation and no arithmetic: x, y
		// default to the non-bv (sbf) boolean algebra, so the atom's own
		// BA type is not bv-family at all -- widen_atom's very first
		// check must skip it, before needed_width or anything else runs.
		tref src = parse_wff_or_fail("x = y");
		tref atom = find_atom(src, tau::bf_eq);
		CHECK(!is_bv_type_family<node_t>(tree<node_t>::get(atom).get_ba_type()));
		CHECK(widen_atom<node_t>(atom).value_or(nullptr) == atom);
	}
}

// ---------------------------------------------------------------------------
// widen_bv_arithmetic
// ---------------------------------------------------------------------------

TEST_SUITE("bv widening - whole formula pass") {

	TEST_CASE("OFF mode: fm returned unchanged (same tref)") {
		// bv_widening is false by default and no scope guard turns it on
		// here -- widen_bv_arithmetic must be a pure pass-through no-op,
		// checked by pointer identity (hash-consing makes this a valid
		// check for an UNTOUCHED tree: no rewrite means no rebuild at all,
		// so there is no rebuilt-sibling tref-mismatch pitfall here the way
		// there is for widen_atom's own truncating-assignment tests).
		REQUIRE(!bv_widening);
		tref src = parse_wff_or_fail("o:bv[8] = min(x * y, {200})"); // would genuinely widen if ON
		CHECK(widen_bv_arithmetic<node_t>(src).value_or(nullptr) == src);
	}

	TEST_CASE("mixed formula: only the bv atom is rewritten, the sbf atom is left alone") {
		// (x*y <= z) && (a = b): the left conjunct is a genuine bv-family
		// comparison needing widening (W=16, as in widen_atom's own
		// "comparison" test above); the right conjunct, plain `a = b` with
		// no bv annotation, defaults to the non-bv (sbf) boolean algebra
		// (as in widen_atom's own "not bv-family" test) -- same atom nt
		// (bf_eq/bf_lteq both live in widen_bv_arithmetic's collected atom
		// set regardless of BA type), different BA type. Confirms the pass
		// collects atoms by nt across BA types and lets widen_atom's own
		// per-atom no-op check filter out the non-bv one.
		bv_widening_scope widen;
		tref src = parse_wff_or_fail("(x:bv[8] * y <= z) && (a = b)");
		tref bv_atom = find_atom(src, tau::bf_lteq);
		tref sbf_atom = find_atom(src, tau::bf_eq);
		REQUIRE(is_bv_type_family<node_t>(tree<node_t>::get(bv_atom).get_ba_type()));
		REQUIRE(!is_bv_type_family<node_t>(tree<node_t>::get(sbf_atom).get_ba_type()));
		tref direct_widened_bv_atom = widen_atom<node_t>(bv_atom).value_or(nullptr);
		REQUIRE(direct_widened_bv_atom != nullptr);
		CHECK(direct_widened_bv_atom != bv_atom); // sanity: real work to do

		tref w = widen_bv_arithmetic<node_t>(src).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != src);

		// The bv side was rewritten to exactly what widen_atom itself
		// produces (structural comparison -- see widen_atom's own tests
		// for why raw tref equality is the wrong tool across a rebuild
		// that changes a sibling).
		tref w_bv_atom = tree<node_t>::get(w).find_top(is<node_t>(tau::bf_lteq));
		REQUIRE(w_bv_atom != nullptr);
		CHECK(tree<node_t>::subtree_equals(w_bv_atom, direct_widened_bv_atom));

		// The sbf side is untouched: still there, still exactly `a = b`,
		// still not bv-family.
		tref w_sbf_atom = tree<node_t>::get(w).find_top(is<node_t>(tau::bf_eq));
		REQUIRE(w_sbf_atom != nullptr);
		CHECK(tree<node_t>::subtree_equals(w_sbf_atom, sbf_atom));
		CHECK(!is_bv_type_family<node_t>(tree<node_t>::get(w_sbf_atom).get_ba_type()));
	}

	TEST_CASE("quantified formula: a bv atom nested under quantifiers is rewritten") {
		// all x:bv[8] all y all z (x*y <= z): today's inference unifies all
		// three variables to one width (bv[8], from x's own annotation),
		// keeping this a single-width sample -- the point of this test is
		// only that select_top finds the atom despite the wff_all
		// wrappers, not any cross-width interaction.
		bv_widening_scope widen;
		tref src = parse_wff_or_fail("all x:bv[8] all y all z (x * y <= z)");
		tref atom = find_atom(src, tau::bf_lteq);
		REQUIRE(is_bv_type_family<node_t>(tree<node_t>::get(atom).get_ba_type()));
		tref direct = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(direct != nullptr);
		CHECK(direct != atom); // sanity: real work to do

		tref w = widen_bv_arithmetic<node_t>(src).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != src);

		// Semantic check, not a specific root nt: `wff` wraps its operator
		// exactly like `bf` wraps bf_add/etc. (parser/tau.tgf:44-48), so
		// the parsed/rewritten root is a `wff` node whose child(0) is
		// `wff_all` -- not `wff_all` itself. Rather than pin that one-level
		// wrapper shape (fragile if a normalization step or a different
		// parse path adds/removes wrapping), assert the two things that
		// actually matter here: all three quantifiers survive the pass,
		// and the bv atom nested underneath them was genuinely rewritten
		// to widen_atom's own result.
		//
		// select_all (not select_top) is required to count them: each
		// wff_all's own body is itself a `wff` wrapping the next wff_all,
		// so the three quantifiers are nested inside one another, not
		// siblings -- select_top stops descending into a matched node's
		// children ("we are only interested in the top nodes",
		// tree_rewriter.tmpl.h), so it would only ever find the outermost
		// one (x's) and silently miss y's and z's nested underneath it.
		trefs w_quantifiers = tree<node_t>::get(w).select_all(is<node_t>(tau::wff_all));
		CHECK(w_quantifiers.size() == 3);
		tref w_atom = tree<node_t>::get(w).find_top(is<node_t>(tau::bf_lteq));
		REQUIRE(w_atom != nullptr);
		CHECK(tree<node_t>::subtree_equals(w_atom, direct));
	}

	TEST_CASE("no atom at all: fm returned unchanged (same tref)") {
		bv_widening_scope widen;
		tref t = parse_wff_or_fail("T");
		CHECK(widen_bv_arithmetic<node_t>(t).value_or(nullptr) == t);
		// X <= top is no identity under widening, where the exact
		// product can pass the top of bv[8]: the atom is kept and widened.
		tref kept = parse_wff_or_fail("x:bv[8] * y <= { 255 }:bv[8]");
		tref wide = widen_bv_arithmetic<node_t>(kept).value_or(nullptr);
		REQUIRE(wide != nullptr);
		CHECK(tree<node_t>::get(find_atom(wide, tau::bf_lteq)).get_ba_type()
			== bv_type_id<node_t>(16));
		CHECK(bv_invalid<node_t>(wide));
	}

	TEST_CASE("all atoms already at base width: fm returned unchanged (same tref)") {
		// Every atom is a no-op for widen_atom (no growing arithmetic, or
		// not bv at all), so `changes` stays empty and the pass must not
		// rebuild anything.
		bv_widening_scope widen;
		tref src = parse_wff_or_fail(
			"(x:bv[8] = y) && (a = b) && (z:bv[8] - w <= k)");
		CHECK(widen_bv_arithmetic<node_t>(src).value_or(nullptr) == src);
	}

	TEST_CASE("several atoms with different widths are each widened to their own W") {
		bv_widening_scope widen;
		tref src = parse_wff_or_fail(
			"(x:bv[8] * y <= z) && (o:bv[8] = a + b) && (p:bv[8] = q)");
		// The atom that needs nothing (p = q: both sides bare), captured
		// before the pass to compare against afterwards.
		tref pq = nullptr;
		for (tref e : tree<node_t>::get(src).select_top(is<node_t>(tau::bf_eq))) {
			const auto& en = tree<node_t>::get(e);
			if (tree<node_t>::get(en.child(0))[0].value.nt == tau::variable
				&& tree<node_t>::get(en.child(1))[0].value.nt == tau::variable)
					pq = e;
		}
		REQUIRE(pq != nullptr);

		tref w = widen_bv_arithmetic<node_t>(src).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != src);
		// x*y <= z: comparison at W = 16.
		tref cmp = tree<node_t>::get(w).find_top(is<node_t>(tau::bf_lteq));
		REQUIRE(cmp != nullptr);
		CHECK(tree<node_t>::get(cmp).get_ba_type() == bv_type_id<node_t>(16));
		// o = a + b: assignment, W = 9 inside one truncating (bv[8]) cast;
		// p = q: left byte-identical.
		trefs eqs = tree<node_t>::get(w).select_top(is<node_t>(tau::bf_eq));
		REQUIRE(eqs.size() == 2);
		size_t widened_eqs = 0, untouched_eqs = 0;
		for (tref e : eqs) {
			std::vector<size_t> widths_found;
			collect_cast_widths(e, widths_found);
			if (widths_found.empty()) {
				++untouched_eqs;
				CHECK(tree<node_t>::subtree_equals(e, pq));
			} else {
				++widened_eqs;
				CHECK(std::count(widths_found.begin(), widths_found.end(), 8) == 1);
				CHECK(std::count(widths_found.begin(), widths_found.end(), 9) == 2);
			}
		}
		CHECK(widened_eqs == 1);
		CHECK(untouched_eqs == 1);
		// The whole pass is a fixed point of itself.
		CHECK(widen_bv_arithmetic<node_t>(w).value_or(nullptr) == w);
	}

	TEST_CASE("atoms under negation and disjunction are rewritten too") {
		bv_widening_scope widen;
		tref src = parse_wff_or_fail("!(x:bv[8] * y <= z) || (o:bv[8] != a * b)");
		tref w = widen_bv_arithmetic<node_t>(src).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(w != src);
		// The negated comparison (whatever nt the hooks fold `!(<=)` to)
		// is extended to 16 ...
		tref cmp = tree<node_t>::get(w).find_top(is<node_t>({
			tau::bf_lt, tau::bf_nlt, tau::bf_lteq, tau::bf_nlteq,
			tau::bf_gt, tau::bf_ngt, tau::bf_gteq, tau::bf_ngteq }));
		REQUIRE(cmp != nullptr);
		CHECK(tree<node_t>::get(cmp).get_ba_type() == bv_type_id<node_t>(16));
		// ... and the inequality assignment truncates back to 8.
		tref neq = tree<node_t>::get(w).find_top(is<node_t>(tau::bf_neq));
		REQUIRE(neq != nullptr);
		std::vector<size_t> widths_found;
		collect_cast_widths(neq, widths_found);
		CHECK(std::count(widths_found.begin(), widths_found.end(), 8) == 1);
		CHECK(std::count(widths_found.begin(), widths_found.end(), 16) == 2);
	}

	TEST_CASE("nullptr propagation: any atom hitting the D4 cap aborts the whole pass") {
		// Two conjuncts: the first would need W=16 (exceeds the capped
		// bv_max_width=12, exactly like widen_atom's own "cap exceeded"
		// test), the second is a perfectly fine, small bv atom (W=9, well
		// under the cap) that WOULD be rewritten successfully in isolation.
		// widen_bv_arithmetic must still return nullptr overall: one
		// atom's cap violation aborts the whole pass, not just its own
		// atom -- LOG_ERROR noise from the cap-violating atom is expected
		// here, exactly as in widen_atom's own cap test.
		bv_widening_scope widen;
		bv_max_width_scope cap(12); // x*y at bv[8] needs 16 > 12
		tref src = parse_wff_or_fail("(o:bv[8] = min(x * y, z)) && (p:bv[8] = w + w2)");
		CHECK(widen_bv_arithmetic<node_t>(src).value_or(nullptr) == nullptr);
	}
}

// ---------------------------------------------------------------------------
// Pipeline integration + end-to-end cvc5 semantics.
//
// Every case below turns `bv_widening` on BEFORE parsing, not merely
// before calling widen_bv_arithmetic: term_add/term_sub/term_mul's
// fit-gated constant folding checks the SAME global flag at
// construction time, and deliberately leaves an overflowing constant
// operation (e.g. `{16}*{16}` at bv[8]) symbolic -- unfolded -- exactly
// when bv_widening is on, so that the tree still contains a genuine
// bf_mul/bf_add/bf_sub node for widen_bv_arithmetic's needed_width to see.
// Parsing the same source with the flag off folds it immediately via
// ordinary (wrapping) bv hardware semantics, which is what the "modular"
// half of each pair below relies on.
// ---------------------------------------------------------------------------

TEST_SUITE("bv widening - end-to-end semantics (cvc5)") {

	// Every case below drives the flag with the bv_widening_scope RAII guard
	// rather than assigning the global by hand: a REQUIRE failure inside a
	// hand-flipped case would unwind past the restoring assignment and leak
	// `bv_widening = true` into every later case in the binary. Where a case
	// needs BOTH truth values, the widened half runs inside an explicit
	// inner scope (the flag must be ON at PARSE time -- see the block
	// comment above) and the modular half after it, preserving exactly the
	// ordering the hand flips had.

	TEST_CASE("mul comparison no longer wraps") {
		// {16}*{16} = 256 -> modular bv[8] gives 0 <= 10 TRUE;
		// exact 256 <= 10 FALSE.
		tref fm = nullptr;
		{
			bv_widening_scope widen;
			fm = parse_wff_or_fail("{ 16 }:bv[8] * { 16 }:bv[8] <= { 10 }:bv[8]");
			CHECK( bv_invalid<node_t>(
				widen_bv_arithmetic<node_t>(fm).value_or(nullptr)) );
		}
		REQUIRE(!bv_widening);
		CHECK( bv_valid<node_t>(fm) );
	}

	TEST_CASE("guard-free checked multiply") {
		bv_widening_scope widen;
		// o:bv[8] = min({16}*{16}, {200}): exact min(256,200)=200 ->
		// the truncating (bv[8]) cast is lossless and o solves to 200.
		auto fm = parse_wff_or_fail("o = min({ 16 }:bv[8] * { 16 }:bv[8], { 200 }:bv[8])");
		auto sol = solve_bv<node_t>(widen_bv_arithmetic<node_t>(fm).value_or(nullptr)).value();
		REQUIRE(sol.has_value());
		// `o` is the sole free variable (every other subterm is a
		// constant): the size==1 idiom,
		// then read the model's constant the way
		// bf_shl_shift_amount/test_bv_widening.cpp:499 already does
		// (getBitVectorValue(10) on the ba_constant's underlying bv).
		REQUIRE(sol.value().size() == 1);
		const tref val = sol.value().begin()->second;
		CHECK(std::get<bv>(tree<node_t>::get(val)[0].get_ba_constant())
			.getBitVectorValue(10) == "200");
	}

	TEST_CASE("saturating add via min") {
		bv_widening_scope widen;
		// o:bv[8] = min({200}+{90}, {250}): exact sum 290 at W=9 (bf_add
		// is max(l,r)+1 = 9, well clear of 511), min(290,250)=250,
		// truncates losslessly (250 <= 255) -> o solves to 250. (250, not
		// 255: 255 is bv[8]'s all-ones top element, which the comparison
		// hooks canonicalize to a distinct `bf_t` node rather than a
		// plain ba_constant -- picking 250 keeps the model-value read
		// below a single, unambiguous code path.)
		// Same solve+model-check shape as the checked-multiply case.
		auto fm = parse_wff_or_fail("o = min({ 200 }:bv[8] + { 90 }:bv[8], { 250 }:bv[8])");
		auto sol = solve_bv<node_t>(widen_bv_arithmetic<node_t>(fm).value_or(nullptr)).value();
		REQUIRE(sol.has_value());
		REQUIRE(sol.value().size() == 1);
		const tref val = sol.value().begin()->second;
		CHECK(std::get<bv>(tree<node_t>::get(val)[0].get_ba_constant())
			.getBitVectorValue(10) == "250");
	}

	// The interpreter and the data game replace the variables of an
	// elaborated formula by values and normalize it again. A shift by a
	// variable amount runs at the width of its atom and may wrap there: at
	// one bit x << x is 0 for x = 1. With x replaced by 1 the shift is one
	// by a literal, which the pass computes exactly -- 2, at two bits --
	// unless the width chosen for the symbolic atom stays.
	TEST_CASE("a shift by a variable amount keeps its width under substitution") {
		bv_widening_scope widen;
		tref fm = parse_wff_or_fail("x:bv[1] << x = 0");
		tref wide = widen_bv_arithmetic<node_t>(fm).value_or(nullptr);
		REQUIRE(wide != nullptr);
		CHECK( bv_valid<node_t>(wide) ); // 0 << 0 = 0, 1 << 1 = 0

		tref ground = with_values(wide, { { "x:bv[1]", "1:bv[1]" } });
		tref again = widen_bv_arithmetic<node_t>(ground).value_or(nullptr);
		CHECK(again == ground);
		CHECK( bv_valid<node_t>(again) );
	}

	TEST_CASE("a shift by a variable amount under a sum keeps its width under substitution") {
		bv_widening_scope widen;
		// W = 9. For x = 255, y = 1, z = 10: 510 + 10 wraps to 8 <= 9.
		// Widened again at 10 bits it would be 520 <= 9.
		tref fm = parse_wff_or_fail("(x:bv[8] << y) + z <= k");
		tref wide = widen_bv_arithmetic<node_t>(fm).value_or(nullptr);
		REQUIRE(wide != nullptr);
		tref ground = with_values(wide, { { "x:bv[8]", "1:bv[8]" },
			{ "y:bv[8]", "{ 1 }:bv[8]" }, { "z:bv[8]", "{ 10 }:bv[8]" },
			{ "k:bv[8]", "{ 9 }:bv[8]" } });
		// the pass gives the atom the folds the substitution held, once
		tref again = widen_bv_arithmetic<node_t>(ground).value_or(nullptr);
		REQUIRE(again != nullptr);
		CHECK(widen_bv_arithmetic<node_t>(again).value_or(nullptr) == again);
		CHECK( bv_valid<node_t>(again) );
		// some inputs known, the others not yet: the same
		tref partly = rewriter::replace<node_t>(wide, subtree_map<node_t, tref>{
			{ parse_bf_or_fail("x:bv[8]"), parse_bf_or_fail("{ 3 }:bv[8]") },
			{ parse_bf_or_fail("y:bv[8]"), parse_bf_or_fail("{ 8 }:bv[8]") } });
		CHECK(widen_bv_arithmetic<node_t>(partly).value_or(nullptr) == partly);
	}

	// The same for a subtraction that goes below 0, which wraps at the
	// width of its atom.
	TEST_CASE("a subtraction under a sum keeps its width under substitution") {
		bv_widening_scope widen;
		// W = 9. For x = 0, y = 3, z = 1: (509 + 1) >> 2 = 127 <= 127.
		// Widened again at 10 bits it would be (1021 + 1) >> 2 = 255.
		tref fm = parse_wff_or_fail("((x:bv[8] - y) + z) >> { 2 }:bv[8] <= k");
		tref wide = widen_bv_arithmetic<node_t>(fm).value_or(nullptr);
		REQUIRE(wide != nullptr);
		tref ground = with_values(wide, { { "x:bv[8]", "0:bv[8]" },
			{ "y:bv[8]", "{ 3 }:bv[8]" }, { "z:bv[8]", "{ 1 }:bv[8]" },
			{ "k:bv[8]", "{ 127 }:bv[8]" } });
		tref again = widen_bv_arithmetic<node_t>(ground).value_or(nullptr);
		CHECK(again == ground);
		CHECK( bv_valid<node_t>(again) );
	}

	// A complement fills the width it is taken at, and a sum above it can
	// wrap there: the side stays as widened when its variables are
	// replaced, and keeps the value it has at W = 9. A quotient by 0 is the
	// largest value of its dividend's width at any W. Each ground formula
	// gets the folds its substitution held from the first pass, and is a
	// fixed point after it.
	TEST_CASE("a complement or a division under a sum stays as widened under substitution") {
		bv_widening_scope widen;
		auto settled = [](tref ground) {
			tref once = widen_bv_arithmetic<node_t>(ground).value_or(nullptr);
			REQUIRE(once != nullptr);
			CHECK(widen_bv_arithmetic<node_t>(once).value_or(nullptr) == once);
			return once;
		};
		// at 9 bits 5' = 506, and 506 + 10 = 516 wraps to 4 <= 7
		tref fm = parse_wff_or_fail("x:bv[8]' + y <= z");
		tref wide = widen_bv_arithmetic<node_t>(fm).value_or(nullptr);
		REQUIRE(wide != nullptr);
		tref ground = with_values(wide, { { "x:bv[8]", "{ 5 }:bv[8]" },
			{ "y:bv[8]", "{ 10 }:bv[8]" }, { "z:bv[8]", "{ 7 }:bv[8]" } });
		CHECK( bv_valid<node_t>(settled(ground)) );

		// 9 / 0 = 255, the largest value of 8 bits, and 255 + 1 = 256 > 7
		fm = parse_wff_or_fail("x:bv[8] / y + z <= k");
		wide = widen_bv_arithmetic<node_t>(fm).value_or(nullptr);
		REQUIRE(wide != nullptr);
		ground = with_values(wide, { { "x:bv[8]", "{ 9 }:bv[8]" },
			{ "y:bv[8]", "0:bv[8]" }, { "z:bv[8]", "{ 1 }:bv[8]" },
			{ "k:bv[8]", "{ 7 }:bv[8]" } });
		CHECK( bv_unsat<node_t>(settled(ground)) );

		// Values whose comparison a wrong width changes. At 9 bits
		// 250' + 1 = 262 <= 255 + 10; at 10 bits 250' + 1 = 774.
		fm = parse_wff_or_fail("x:bv[8]' + y <= z + k");
		wide = widen_bv_arithmetic<node_t>(fm).value_or(nullptr);
		REQUIRE(wide != nullptr);
		ground = with_values(wide, { { "x:bv[8]", "{ 250 }:bv[8]" },
			{ "y:bv[8]", "{ 1 }:bv[8]" }, { "z:bv[8]", "{ 255 }:bv[8]" },
			{ "k:bv[8]", "{ 10 }:bv[8]" } });
		CHECK( bv_valid<node_t>(settled(ground)) );
		// 9 / 0 + 0 = 255, not below 255
		fm = parse_wff_or_fail("k:bv[8] < x / y + z");
		wide = widen_bv_arithmetic<node_t>(fm).value_or(nullptr);
		REQUIRE(wide != nullptr);
		ground = with_values(wide, { { "x:bv[8]", "{ 9 }:bv[8]" },
			{ "y:bv[8]", "0:bv[8]" }, { "z:bv[8]", "0:bv[8]" },
			{ "k:bv[8]", "{ 255 }:bv[8]" } });
		CHECK( bv_unsat<node_t>(settled(ground)) );
	}

	// A ground side that subtracts below 0 under a sum: no hook folds it,
	// and with no cast in it every further pass took the atom for a fresh
	// one and gave it one more bit, changing what the subtraction wraps to.
	TEST_CASE("a ground subtraction under a sum is widened once") {
		bv_widening_scope widen;
		tref fm = parse_wff_or_fail(
			"((0:bv[3] - { 3 }:bv[3]) + { 1 }:bv[3]) >> { 2 }:bv[3] = { 3 }:bv[3]");
		tref once = widen_bv_arithmetic<node_t>(fm).value_or(nullptr);
		REQUIRE(once != nullptr);
		INFO("widened once: " << tree<node_t>::get(once).to_str());
		// at W = 4: 0 - 3 = 13, and (13 + 1) >> 2 = 3. At 5 bits it
		// would be (29 + 1) >> 2 = 7.
		CHECK( bv_valid<node_t>(once) );
		tref twice = widen_bv_arithmetic<node_t>(once).value_or(nullptr);
		CHECK(twice == once);
	}

	// A cast the user writes is not a width the pass chose (see the case
	// in "atom elaboration shapes"). For x = 2, y = 0 the sum is 0 and the
	// shift 8 at the four bits the sum needs; taken at three bits, the
	// shift wrapped to 0 too. And no three-bit y but 1 squares to 1
	// exactly, though 3 * 3 wraps to 1 at three bits.
	TEST_CASE("user casts at the atom's width do not decide its width") {
		bv_widening_scope widen;
		tref fm = parse_wff_or_fail("((bv[3]) y:bv[1] + (bv[3]) y:bv[1])"
			" != (((bv[3]) x:bv[2]) << (bv[3]) x:bv[2])");
		tref wide = widen_bv_arithmetic<node_t>(fm).value_or(nullptr);
		REQUIRE(wide != nullptr);
		tref ground = with_values(wide, { { "x:bv[2]", "{ 2 }:bv[2]" },
			{ "y:bv[1]", "0:bv[1]" } });
		tref again = widen_bv_arithmetic<node_t>(ground).value_or(nullptr);
		REQUIRE(again != nullptr);
		CHECK( bv_valid<node_t>(again) );

		fm = parse_wff_or_fail("(bv[3]) y:bv[2] * (bv[3]) y:bv[2] != { 1 }:bv[3]"
			" || y:bv[2] = { 1 }:bv[2]");
		wide = widen_bv_arithmetic<node_t>(fm).value_or(nullptr);
		REQUIRE(wide != nullptr);
		CHECK( bv_valid<node_t>(wide) );
	}

	TEST_CASE("subtraction underflow wraps at W (D1)") {
		// {20}*{15} - {10} <= {50}: bf_sub's own rule is `max(l, r)` (it
		// never grows on its own), but here it sits ABOVE a widened mul
		// (needed_width(bf_mul(20,15)) = 8+8 = 16), so its own width is
		// inherited as max(16, 8) = 16, not the base width 8 -- "identical
		// to today" only holds when sub's operands are both already at
		// base_w, which is NOT the case here.
		// modular (bv_widening off): 20*15 mod 256 = 44 (cvc5 8-bit
		// hardware multiply); 44 - 10 = 34 (no underflow); 34 <= 50 TRUE.
		// exact (W=16): 20*15 = 300 (fits in 16 bits, no wrap);
		// 300 - 10 = 290 (16-bit, no underflow); 290 <= 50 FALSE.
		tref fm = nullptr;
		{
			bv_widening_scope widen;
			fm = parse_wff_or_fail("({ 20 }:bv[8] * { 15 }:bv[8]) - { 10 }:bv[8] "
				"<= { 50 }:bv[8]");
			CHECK( bv_invalid<node_t>(
				widen_bv_arithmetic<node_t>(fm).value_or(nullptr)) );
		}
		REQUIRE(!bv_widening);
		CHECK( bv_valid<node_t>(fm) );
	}

	TEST_CASE("complement fold: X <= top element is no identity under widening") {
		// `{255}:bv[8]` is the top element of bv[8], and `X <= 1` holds for
		// every X of the type. Under widening X is exact: {16} * {16} is 256
		// at 16 bits, its complement at W = 16 is 65279, above 255. So the
		// fold waits for the pass (bv_widening_exceeds_type), and the atom is
		// false widened, true modular.
		tref fm = nullptr;
		{
			bv_widening_scope widen;
			fm = parse_wff_or_fail(
				"({ 16 }:bv[8] * { 16 }:bv[8])' <= { 255 }:bv[8]");
			tref widened = widen_bv_arithmetic<node_t>(fm).value_or(nullptr);
			REQUIRE(widened != nullptr);
			CHECK( bv_unsat<node_t>(widened) );
		}
		REQUIRE(!bv_widening);
		fm = parse_wff_or_fail("({ 16 }:bv[8] * { 16 }:bv[8])' <= { 255 }:bv[8]");
		CHECK( bv_valid<node_t>(fm) );
	}

	TEST_CASE("complement at W (amended D3): exact vs modular, solver-checked") {
		// ex x ((x * {255})' <= {200}): bf_neg's rule is `w = l` -- it runs
		// AT its operand's own computed width, which here is the widened
		// 16-bit product (amended D3: complement does not drop back to the
		// atom's base width). Avoids the previous case's trap: {200} is an
		// ordinary bv[8] constant (neither 0 nor 255), so no comparison
		// identity fires, and this is a genuine ex-quantified atom that
		// must actually reach the solver.
		//
		// modular (bv_widening off, native bv[8] hardware arithmetic): as
		// x ranges over 0..255, x*255 mod 256 = (256 - x) mod 256 takes
		// EVERY value in [0,255] (255 is -1 mod 256, so this is a
		// bijection); its one's complement (255 - that value) therefore
		// also ranges over all of [0,255]. Concretely x=1: 1*255 mod 256 =
		// 255, complement = 255-255 = 0, and 0 <= 200 -- so `ex x (...)`
		// is SAT.
		// exact (W=16, no wrap since x*255 <= 255*255 = 65025 < 65536):
		// the exact product ranges over [0, 65025], so the exact 16-bit
		// complement (65535 - product) ranges over [65535-65025, 65535] =
		// [510, 65535] -- ALWAYS >= 510, so "<= 200" can never hold for
		// ANY x: UNSAT.
		auto fm = parse_wff_or_fail("ex x ((x:bv[8] * { 255 }:bv[8])' <= { 200 }:bv[8])");
		CHECK( bv_sat<node_t>(fm) ); // modular
		{
			bv_widening_scope widen;
			tref widened = widen_bv_arithmetic<node_t>(fm).value_or(nullptr);
			REQUIRE(widened != nullptr);
			INFO("widened formula: " << tree<node_t>::get(widened).to_str());
			CHECK( bv_unsat<node_t>(widened) ); // exact
		}
	}

	// Defs-expansion probe: `normalizer<node_t>` is the SAME shared pipeline
	// entry `normalizer(rr)` reaches after `nso_rr_apply` has already
	// expanded `fn`'s definition (normalizer.tmpl.h: normalizer(const
	// rr<node>&) calls nso_rr_apply, THEN normalize_with_temp_simp
	// directly, where the widening hook now sits at the very top). If
	// widening ran BEFORE the ref were expanded instead, the
	// atom's left side would still be an opaque bf_ref, needed_width would
	// return 0 (its documented "opaque subterm" case), and widen_atom
	// would skip the atom entirely -- leaving it modular (deciding TRUE
	// below) even with the flag on. Deciding FALSE therefore proves both
	// that the pass is wired into the real pipeline AND that it runs after
	// definition expansion, not before.
	TEST_CASE("defs probe: widening reaches an expanded definition's arithmetic") {
		// The head's argument MUST carry an explicit base-type annotation
		// (`x:bv[8]`) -- an unannotated definition head/argument defaults
		// to `:tau` (a known project trap: see
		// test_integration-ba_types_inference.cpp's "consistent
		// definitions and references are accepted", `f(x:bv[8]) := x.`),
		// and calling an inferred-:tau `fn` with a bv[8] argument is a
		// genuine type conflict (Debug asserts/aborts on it; Release
		// reports "Incompatible type information").
		const char* sample =
			"fn(x:bv[8]) := x * x."
			"fn({ 16 }:bv[8]) <= { 10 }:bv[8].";
		// modular: fn(16) = 16*16 mod 256 = 0; 0 <= 10 decides TRUE.
		CHECK(normalize_and_check(sample, tau::wff_t));
		// exact: fn(16) = 256 (W=16, no wrap); 256 <= 10 decides FALSE.
		bv_widening_scope widen;
		CHECK(normalize_and_check(sample, tau::wff_f));
	}

	// Route/eliminability audit: a widened atom carries a
	// bf_cast (the (bv[16]) upcast on its operands); has_bv_arithmetic
	// (solver.tmpl.h) already treats bf_cast as arithmetic, so a widened
	// atom routes to solve_bv, not lgrs. A quantified widened atom must
	// still decide correctly through the FULL stack (is_tau_formula_sat),
	// not be silently dropped by a blasting-classification mismatch
	// between has_bv_arithmetic and atom_arith_verdict's
	// blasting_unsupported lambda (eliminability.tmpl.h:138).
	TEST_CASE("route/eliminability audit: quantified widened atom stays satisfiable") {
		bv_widening_scope widen;
		// ex x (x*x <= {200}): x=0 makes 0<=200 true even at the exact
		// (widened, W=16) width, so this must decide SAT through the full
		// is_tau_formula_sat stack exactly as it would unwidened.
		const char* sample = "ex x (x * x <= { 200 }:bv[8]).";
		auto nso_rr = get_nso_rr(sample);
		REQUIRE(nso_rr.has_value());
		tref normalized = normalizer<node_t>(nso_rr.value()).value_or(nullptr);
		REQUIRE(normalized != nullptr);
		CHECK(is_tau_formula_sat<node_t>(normalized).value_or(false));
	}

	// An interval is one atom, and its three sides take one width. The
	// construction hook reads `a <= x <= b` as two comparisons; it used to
	// split first, so each comparison was widened on its own and the
	// middle term computed twice, at two widths.
	TEST_CASE("the two comparisons of an interval share its width") {
		tref fm = nullptr;
		{
			bv_widening_scope widen;
			fm = parse_wff_or_fail("{ 2 }:bv[2] <= (x:bv[2] - { 3 }:bv[2])"
				" <= ({ 3 }:bv[2] + y:bv[2])");
			INFO("built: " << tree<node_t>::get(fm).to_str());
			// both at the three bits the sum needs
			trefs atoms = tree<node_t>::get(fm).select_top(
				is<node_t>(tau::bf_lteq));
			REQUIRE(atoms.size() == 2);
			for (tref atom : atoms)
				CHECK(tree<node_t>::get(atom).get_ba_type()
					== bv_type_id<node_t>(3));
			// the pass has nothing left to widen
			CHECK(widen_bv_arithmetic<node_t>(fm).value_or(nullptr) == fm);

			// 2 <= 0 - 3 <= 3 + 3 at three bits: 2 <= 5 <= 6
			fm = parse_wff_or_fail("{ 2 }:bv[2] <= (0:bv[2] - { 3 }:bv[2])"
				" <= ({ 3 }:bv[2] + { 3 }:bv[2])");
			CHECK( bv_valid<node_t>(
				widen_bv_arithmetic<node_t>(fm).value_or(nullptr)) );
			// with variables bound to the same values
			fm = parse_wff_or_fail("x:bv[2] = 0 && y:bv[2] = { 3 }:bv[2]"
				" && { 2 }:bv[2] <= (x - { 3 }:bv[2]) <= ({ 3 }:bv[2] + y)");
			CHECK( bv_sat<node_t>(
				widen_bv_arithmetic<node_t>(fm).value_or(nullptr)) );
		}
		REQUIRE(!bv_widening);
		// modular: 0 - 3 is 1 and 3 + 3 is 2 at two bits, and 2 <= 1 fails
		fm = parse_wff_or_fail("{ 2 }:bv[2] <= (0:bv[2] - { 3 }:bv[2])"
			" <= ({ 3 }:bv[2] + { 3 }:bv[2])");
		CHECK( bv_unsat<node_t>(fm) );
	}

	TEST_CASE("an interval that needs no more bits is split as before") {
		tref modular = parse_wff_or_fail("{ 1 }:bv[4] <= x:bv[4] <= { 3 }:bv[4]");
		bv_widening_scope widen;
		tref fm = parse_wff_or_fail("{ 1 }:bv[4] <= x:bv[4] <= { 3 }:bv[4]");
		CHECK(tree<node_t>::subtree_equals(fm, modular));
		CHECK(tree<node_t>::get(fm).find_top(is<node_t>(tau::bf_interval))
			== nullptr);
	}

	TEST_CASE("an interval over the cap stays whole and reports the cap") {
		bv_widening_scope widen;
		bv_max_width_scope cap(12);
		// One atom of 16 bits for the product, past the cap of 12: the
		// interval is not split, and the pass reports the cap on it.
		tref fm = parse_wff_or_fail(
			"{ 2 }:bv[8] <= (x:bv[8] * y:bv[8]) <= z:bv[8]");
		CHECK(tree<node_t>::get(fm).find_top(is<node_t>(tau::bf_interval))
			!= nullptr);
		result<tref> widened = widen_bv_arithmetic<node_t>(fm);
		CHECK_FALSE(widened.has_value());
		CHECK(widened.has_error());
	}

	// A stricter variant of the audit above: `x * {3}` (a genuine constant
	// factor) is the shape get_bvmul_arguments<node>/atom_arith_verdict's
	// `blasting_unsupported` lambda considers blasting-SUPPORTED --
	// classifying the widened atom `blasteable` -- yet after widening the
	// non-constant operand is `(bv[16]) x`, a bf_cast, not a bare
	// variable. Reading confirms this is not actually a gap:
	// bv_predicate_blasting.tmpl.h's own traversal has a dedicated
	// `case tau::bf_cast` (line ~920, pre-existing, unrelated to this
	// feature -- casts were already legal user syntax) that introduces an
	// auxiliary variable plus a linking `bvcast` predicate for any cast
	// node it visits, so a widened `bf_cast`-wrapped operand is blasted
	// like any other cast, not a special or unsupported case. Kept as an
	// empirical guard rather than relying on that reading alone: x=0
	// trivially satisfies the atom under both modular and exact semantics.
	TEST_CASE("route/eliminability audit: widened constant-factor mul stays satisfiable") {
		bv_widening_scope widen;
		const char* sample = "ex x (x:bv[8] * { 3 }:bv[8] <= { 200 }:bv[8]).";
		auto nso_rr = get_nso_rr(sample);
		REQUIRE(nso_rr.has_value());
		tref normalized = normalizer<node_t>(nso_rr.value()).value_or(nullptr);
		REQUIRE(normalized != nullptr);
		CHECK(is_tau_formula_sat<node_t>(normalized).value_or(false));
	}

	// Post-review fix: a D4 cap violation (needed width W exceeds a
	// capped bv_max_width) makes widen_bv_arithmetic return nullptr,
	// which normalize_with_temp_simp/normalize_non_temp now propagate
	// (`if (!fm) return nullptr;`). Before
	// this round's fix, none of the many call sites of those two
	// functions across solver.tmpl.h/satisfiability.tmpl.h/
	// interpreter.tmpl.h/normalizer.tmpl.h checked for that nullptr
	// before dereferencing it -- in Debug this SIGABRT'd (an assertion
	// deep in tree<node>::get on a null tref); in Release it was
	// undefined behavior. This drives the cap violation through a real,
	// public entry point (is_tau_formula_sat, which calls
	// normalize_with_temp_simp directly) and asserts a clean `false`
	// (unsat, a conservative "cannot decide" answer -- not a proof, and
	// not a crash).
	TEST_CASE("D4 cap violation through a real entry point fails cleanly, not a crash") {
		bv_widening_scope widen;
		bv_max_width_scope cap(12); // x*y at bv[8] needs W=16 > 12
		auto fm = parse_wff_or_fail("o:bv[8] = x * y");
		CHECK( !is_tau_formula_sat<node_t>(fm).value_or(false) );
	}

	// Second post-review round: normalizer<node>(tref) (normalizer.tmpl.h,
	// a thin `return normalize_with_temp_simp<node>(fm);` wrapper) has its
	// own call sites that were still unguarded -- api<node_t>::
	// get_interpreter (api.tmpl.h) is the public entry point for building
	// an executable interpreter, and it already had a pre-existing guard
	// (`if (!normalized) return {};`, predating this feature, for other
	// nullptr sources) immediately after its own normalizer<node>() call.
	// This drives the SAME D4 cap violation through that real, public
	// entry point with a genuine executable (io-var-carrying) spec, and
	// confirms it now also fails cleanly for this new nullptr source.
	//
	// This does NOT reach interpreter<node_t>::make_interpreter's OWN
	// internal `spec = normalizer<node>(spec);` guard (interpreter.tmpl.h
	// ~571): api::get_interpreter normalizes and null-checks BEFORE ever
	// calling make_interpreter, so a cap violation is always caught one
	// layer up from here. make_interpreter's own guard is reachable
	// instead via the REPL/CLI `run(tref, ...)` path
	// (interpreter.tmpl.h's `run` function calls make_interpreter
	// directly on a freshly-parsed, not-yet-normalized spec) -- exercising
	// THAT specific path would need constructing a raw io_context<node_t>
	// and driving the REPL/CLI runner directly, which none of the
	// existing unit-test infrastructure in this file sets up; noting this
	// explicitly rather than reaching for it.
	TEST_CASE("D4 cap violation through get_interpreter fails cleanly, not a crash") {
		bv_widening_scope widen;
		bv_max_width_scope cap(12); // i[t]*i[t] at bv[8] needs W=16 > 12
		tref fm = tau_api::get_formula("o[t]:bv[8] = i[t]:bv[8] * i[t]:bv[8]").value_or(nullptr);
		REQUIRE(fm != nullptr);
		auto maybe_i = tau_api::get_interpreter(fm);
		CHECK(!maybe_i.has_value());
	}

	// pwr-update repro: an interpreter update submitted through the
	// u stream widens to exactly the shape
	// "always o1[t]:bv[8] = min(i2[t]:bv[8] * {3}:bv[8], {100}:bv[8])"
	// (confirmed by a trace-level rerun: the printed u value carried the
	// fully elaborated "(bv[8]) min(((bv[16]) i2[t]*{3}), {100}) = o1[t]"
	// shape). This pins that exact clause shape as satisfiable AND
	// executable in isolation, through both is_tau_formula_sat (basic
	// satisfiability) and transform_to_execution (the actual gate
	// get_executable_spec/compute_part_continuations uses to decide
	// whether an interpreter can run a spec part) -- confirming no defect
	// in the widened temporal/QE path for this update-shaped assignment.
	//
	// Fresh stream names o9/i9, unused elsewhere in this file, sidestep
	// the global stream-name-type registry trap documented in
	// test_integration-bv_stress_check.cpp -- definitions<node_t>::
	// instance() persists a name's type for the whole process; clearing
	// it first is a defensive, belt-and-braces measure since o9/i9 are
	// otherwise fresh here. Names must start with the io_context
	// classifier's recognized prefixes -- 'i'/'o'/'u'/'this' -- an
	// arbitrary name like p1/q2 is rejected by update_types before
	// parsing even gets to the formula itself.
	TEST_CASE("pwr minimal repro: update-shaped bv assignment is satisfiable and executable") {
		definitions<node_t>::instance().clear();
		bv_widening_scope widen;
		const char* sample = "always o9[t]:bv[8] = "
			"min(i9[t]:bv[8] * { 3 }:bv[8], { 100 }:bv[8]).";
		auto nso_rr = get_nso_rr(sample);
		REQUIRE(nso_rr.has_value());
		tref normalized = normalizer<node_t>(nso_rr.value()).value_or(nullptr);
		REQUIRE(normalized != nullptr);
		INFO("normalized: " << tree<node_t>::get(normalized).to_str());
		CHECK(is_tau_formula_sat<node_t>(normalized).value_or(false));
		tref executable = transform_to_execution<node_t>(normalized).value_or(nullptr);
		INFO("transform_to_execution result: "
			<< (executable ? tree<node_t>::get(executable).to_str()
				: std::string("<nullptr>")));
		CHECK(executable != tau::_F());
		CHECK(executable != nullptr);
	}
}

// ---------------------------------------------------------------------------
// Blasting backend support for widened bv atoms.
//
// atomic_blasting (bv_predicate_blasting.tmpl.h) hoists a fresh auxiliary
// variable for every bf_add/bf_sub/bf_shl/bf_shr/bf_mul/bf_div/bf_mod/
// bf_min/bf_max node it blasts. Before this task, every such hoisted
// variable was typed with the ATOM's own single ba_type (captured once,
// `auto type_id = tau::get(term).get_ba_type();`, term being the whole
// atomic comparison) rather than the specific subterm's own width.
//
// That coincides with the atom's type in two situations: (1) any unwidened
// atom (today's production trees always have one uniform width throughout
// an atom, casts aside -- and bf_cast already reads its OWN target type,
// not the shared type_id), and (2) a widened "extend-all" shape
// (comparisons, both-compound equality, bf_interval): the amended D2/D3
// rule widens EVERY operator uniformly to the atom's own final W, so the
// atom's type and every subterm's type are the same value again.
//
// It breaks for the widened "truncating assignment" shape (o = ...): the
// outer cast resets the ATOM's own type back to base_w, while everything
// INSIDE that cast still runs at the wider, genuinely different W -- see
// widen_atom's own "assignment truncation" tests above. These cases build
// exactly that shape with a real (non-constant-folded) bf_mul/bf_add and
// bf_min node inside it, so the hoisted intermediates' widths actually
// matter to the final bit-level constraints.
//
// Literal-constant-only analogues of the pipeline suite's end-to-end samples (e.g.
// "o = min({16}*{16}, {200})") do NOT exercise this: with both operands
// literal, the widened RHS folds away to a single constant before blasting
// ever sees a bf_mul/bf_min node.
// These cases instead bind the variable side through a separate equality
// conjunct (`x = { 16 }:bv[8] && ... x * { 16 }:bv[8] ...`), which pins the
// value just as deterministically while keeping `x` a genuine `variable`
// node the tree can never constant-fold -- the same idiom the existing
// bv_predicate_blasting integration suite already uses throughout (e.g.
// "ex x (x = { 3 }:bv[4] && x + { 5 }:bv[4] = { 8 }:bv[4])").
// ---------------------------------------------------------------------------

namespace {

// Sets bv_blasting for the lifetime of the enclosing scope and restores
// whatever value it had before, even on a REQUIRE-failure stack unwind --
// same RAII shape as bv_widening_scope/bv_max_width_scope above.
struct bv_blasting_scope {
	bool prev;
	bv_blasting_scope() : prev(bv_blasting) { bv_blasting = true; }
	~bv_blasting_scope() { bv_blasting = prev; }
};

// Direct-call idiom, mirroring tests/integration/test_integration-heuristics-
// bv_predicate_blasting.cpp's own blast_normalize helper: widen (only when
// bv_widening is on -- widen_bv_arithmetic is otherwise a pass-through
// no-op, per the "OFF mode" test above, so calling it unconditionally would
// also be fine, but skipping it when off keeps this helper honest about
// which stage a nullptr came from), blast, then normalize the result down
// to a printed constant.
std::string widen_blast_normalize(tref fm) {
	tref widened = bv_widening ? widen_bv_arithmetic<node_t>(fm).value_or(nullptr) : fm;
	if (!widened) return "widen_error";
	tref blasted = bv_predicate_blasting<node_t>(widened).value_or(nullptr);
	if (!blasted) return "blast_error";
	tref result = normalizer<node_t>(blasted).value_or(nullptr);
	if (!result) return "null";
	return tree<node_t>::get(result).to_str();
}

} // namespace

TEST_SUITE("bv widening - blasting backend (Task 7)") {

	TEST_CASE("checked multiply under truncating assignment: per-subterm width required") {
		// o:bv[8] = min(x * {16}, {200}): needed_width(mul) = 8+8 = 16;
		// min keeps max(16,8) = 16 -- both the mul AND the min node end up
		// typed bv[16], while the atom itself resets to bv[8] (truncating
		// assignment). x is pinned to 16 via a separate equality conjunct
		// so the mul survives blasting as a genuine bf_mul node (a literal
		// "{16}*{16}" would instead fold away to a plain 256:bv[16]
		// constant before blasting ever ran -- see the block comment
		// above). Exact: 16*16 = 256 (fits in 16 bits); min(256,200) =
		// 200; truncating cast to bv[8] is lossless (200 <= 255) -> o
		// must equal 200 for the whole conjunction to hold.
		//
		// Under the pre-fix code, the hoisted "product" (mul) and "result"
		// (min) aux variables are wrongly typed bv[8] instead of bv[16] --
		// this either corrupts the bit-level constraints (silently wrong
		// verdict) or trips a cross-width construction guard (an abort in
		// Debug, an "Incompatible type information" error in Release),
		// per the project's established pattern for that class of defect.
		bv_widening_scope widen;
		bv_blasting_scope blast;
		tref fm = parse_wff_or_fail(
			"ex x ex o (x = { 16 }:bv[8] && "
			"o:bv[8] = min(x * { 16 }:bv[8], { 200 }:bv[8]) && "
			"o = { 200 }:bv[8])");
		CHECK(widen_blast_normalize(fm) == "T");
	}

	TEST_CASE("saturating add under truncating assignment: per-subterm width required") {
		// o:bv[8] = min(x + {90}, {250}): needed_width(add) =
		// max(8,8)+1 = 9; min keeps max(9,8) = 9 -- the add AND the min
		// node end up typed bv[9] while the atom resets to bv[8]. x is
		// pinned to 200 the same way as above. Exact: 200+90 = 290 (fits
		// in 9 bits, max 511, no wrap); min(290,250) = 250; truncating
		// cast to bv[8] is lossless (250 <= 255) -> o must equal 250.
		bv_widening_scope widen;
		bv_blasting_scope blast;
		tref fm = parse_wff_or_fail(
			"ex x ex o (x = { 200 }:bv[8] && "
			"o:bv[8] = min(x + { 90 }:bv[8], { 250 }:bv[8]) && "
			"o = { 250 }:bv[8])");
		CHECK(widen_blast_normalize(fm) == "T");
	}

	TEST_CASE("identity for unwidened trees: same shape, bv_widening off") {
		// Same shape as the checked-multiply case above, bv_widening left
		// at its default (off): with no widening, the mul's own ba_type
		// is bv[8], identical to the atom's own type -- the pre-fix
		// shared-type_id code and the per-subterm fix compute the exact
		// same value here, so this must already pass before this task's
		// fix and must keep passing after it (the brief's "identity for
		// unwidened trees" requirement, pinned as an explicit test rather
		// than only relied on via the full-suite regression run).
		// Modular: 16*16 mod 256 = 0; min(0,200) = 0; o must equal 0.
		REQUIRE(!bv_widening);
		bv_blasting_scope blast;
		tref fm = parse_wff_or_fail(
			"ex x ex o (x = { 16 }:bv[8] && "
			"o:bv[8] = min(x * { 16 }:bv[8], { 200 }:bv[8]) && "
			"o = { 0 }:bv[8])");
		CHECK(widen_blast_normalize(fm) == "T");
	}

	TEST_CASE("decline cleanly: variable*variable multiply is outside blasting's constant-factor limit") {
		// o:bv[8] = min(x * y, {200}), x and y both free variables --
		// neither side of the widened mul is a compile-time constant, so
		// get_bvmul_arguments<node> (bv_predicate_blasting.tmpl.h:25-41)
		// returns (nullptr, nullptr) and atomic_blasting's bf_mul case
		// sets error=true (bv_predicate_blasting_arithmetic.tmpl.h's
		// bvmul requires a constant factor; bv_predicate_blasting.tmpl.h
		// :897-899's "if (!constant) { error = true; break; }"). This is
		// unrelated to this task's fix (the decline happens before
		// build_variable is ever reached) -- kept here as the required
		// "outside blasting's limits" companion case, confirming the
		// widened tree still makes blasting decline CLEANLY (the term
		// unchanged, not nullptr -- a decline is a legitimate value), not
		// crash. Calling bv_predicate_blasting directly (rather than
		// through solver.tmpl.h's has_bv_arithmetic-gated dispatch) means
		// the cvc5 fallback this would normally trigger in production is
		// not reachable from here.
		bv_widening_scope widen;
		bv_blasting_scope blast;
		tref fm = parse_wff_or_fail("o:bv[8] = min(x * y, { 200 }:bv[8])");
		tref widened = widen_bv_arithmetic<node_t>(fm).value_or(nullptr);
		REQUIRE(widened != nullptr);
		CHECK(bv_predicate_blasting<node_t>(widened).value_or(nullptr) == widened);
	}
}

// ---------------------------------------------------------------------------
// Pinned realizability/satisfiability truth-value flips through the
// full `is_tau_formula_sat`/`api<node_t>::realizable` entry points, on vs.
// off. Every earlier end-to-end flip (the pipeline suite above) goes through
// `bv_valid`/`bv_sat` (test_bv_sat_status.h) directly on an explicitly
// `widen_bv_arithmetic`-called tree; these instead exercise the production
// pipeline entry points a caller actually uses (`is_tau_formula_sat` calls
// `normalize_with_temp_simp` -- and hence the widening hook -- internally,
// per satisfiability.tmpl.h:1880; `api::realizable` layers `simplify` +
// `normalize_formula` + `is_tau_formula_sat` on top of that, per
// api.tmpl.h:562-566).
//
// `bv_widening` must be set BEFORE parsing, not just before normalizing:
// the fit-gated constant folding in
// `term_mul`/`term_add`/`term_sub` reads the same global flag at
// construction time and leaves an overflowing constant operation symbolic
// exactly when the flag is on -- so each side of a flip below re-parses the
// SAME source string fresh under the flag state it is checking, rather than
// reusing one parsed tree across both states.
// ---------------------------------------------------------------------------

TEST_SUITE("bv widening - realizability on/off") {

	TEST_CASE("both-compound equality: exact product breaks the modular wrap-to-zero") {
		// {16}*{16} = {0}: LHS is a compound multiply (needed_width =
		// 8+8 = 16); RHS is a plain constant leaf (needed_width = 8) --
		// NEITHER side is a bare storage term (variable/io_var), so this
		// does not qualify for the "truncating assignment" rule. It falls
		// to the general rule ("Equality between two compound sides"):
		// extend both sides to the common W and compare EXACTLY, with
		// nothing to truncate.
		//
		// Modular (bv_widening off): term_mul folds the constant pair at
		// native bv[8] hardware arithmetic: 16*16 mod 256 = 0, so the
		// atom is (some representation of) 0 = 0 -- decided TRUE by
		// is_tau_formula_sat regardless of exactly which construction-
		// time step resolves it (note: {0}:bv[8] is itself canonicalized
		// to the BA bottom element bf_f, symmetric to the {255}->bf_t
		// top-element canonicalization documented in
		// test_bv_ba_hooks.cpp -- needed_width's `case tau::bf_f:` arm
		// treats it as an ordinary base_w leaf, same as a ba_constant, so
		// this does not change the width analysis below) -- SAT.
		// (Asserted, not assigned: the flag is off by default and every
		// case that turns it on does so through the RAII guard, so the
		// modular half only has to state the precondition it relies on.)
		REQUIRE(!bv_widening);
		CHECK(is_tau_formula_sat<node_t>(
			parse_wff_or_fail("{ 16 }:bv[8] * { 16 }:bv[8] = { 0 }:bv[8]")).value_or(false));

		// Exact (bv_widening on, set BEFORE parsing so the fit-gate
		// leaves 16*16 unfolded -- the "load-bearing" ordering the pipeline
		// suite established): W = needed_width(mul) = 16;
		// 16*16 = 256 exactly (fits in 16 bits, no fit-gate trip once
		// widen_bv_arithmetic re-extends both operands to bv[16] during
		// normalization, at which point the mul re-folds to the plain
		// constant {256}:bv[16]); 256 != 0 -> UNSAT.
		bv_widening_scope widen;
		CHECK(!is_tau_formula_sat<node_t>(
			parse_wff_or_fail("{ 16 }:bv[8] * { 16 }:bv[8] = { 0 }:bv[8]")).value_or(false));
	}

	TEST_CASE("both-compound comparison: exact product clears a threshold the modular wrap never reaches") {
		// Reverse-direction companion: {16}*{16} > {200}. Same
		// needed-width analysis (LHS compound mul, RHS plain constant
		// leaf) -- this time the "Comparisons" rule applies (both sides
		// zero-extended to W, compared exactly).
		//
		// Modular: 16*16 mod 256 = 0; 0 > 200 -> FALSE, decided UNSAT by
		// is_tau_formula_sat (the {255}/bf_t "top/bottom operands are not
		// folded by comparisons" trap documented in test_bv_ba_hooks.cpp
		// means the LHS's canonicalized-to-bf_f zero may not fold away at
		// parse time the way the equality case above can -- irrelevant
		// here since is_tau_formula_sat fully normalizes and decides any
		// residual ground atom regardless).
		REQUIRE(!bv_widening);
		CHECK(!is_tau_formula_sat<node_t>(
			parse_wff_or_fail("{ 16 }:bv[8] * { 16 }:bv[8] > { 200 }:bv[8]")).value_or(false));

		// Exact: 256 > 200 -> TRUE -- SAT.
		bv_widening_scope widen;
		CHECK(is_tau_formula_sat<node_t>(
			parse_wff_or_fail("{ 16 }:bv[8] * { 16 }:bv[8] > { 200 }:bv[8]")).value_or(false));
	}

	// Temporal case: a genuine realizability flip through the full
	// always/io-stream stack, checked via api<node_t>::realizable (the
	// spec-level entry point this task's brief names explicitly).
	//
	// Fresh stream name o1, cleared from definitions<node_t>::instance()
	// first as a defensive measure (the global stream-name-type registry
	// trap documented in test_integration-bv_stress_check.cpp) even though
	// grepping this file confirms o1 is not used as a real parsed sample
	// anywhere else in it. "o1" starts with the io_context classifier's
	// recognized 'o' prefix, so it needs no separate stream declaration
	// (matching the "pwr minimal repro" case above).
	TEST_CASE("temporal: always o1*o1=0 && o1>10 flips realizable on/off") {
		definitions<node_t>::instance().clear();
		const char* spec =
			"always (o1[t]:bv[8] * o1[t]:bv[8] = { 0 }:bv[8] "
			"&& o1[t]:bv[8] > { 10 }:bv[8])";
		// o1*o1 = 0 is the same "compound (mul) vs. plain constant"
		// shape as the two non-temporal cases above (needed_width(mul) =
		// 16; RHS constant leaf needed_width = 8 -- neither side is a
		// bare storage term, since the LHS is compound). o1 > 10 is its
		// own independent atom, needed_width = max(8,8) = 8 -- already
		// at base width, so this second conjunct is IDENTICAL under
		// both flag states; only the equality conjunct's meaning changes.
		//
		// Modular (bv_widening off): o1[t] = 16 at every time step
		// satisfies BOTH conjuncts simultaneously: 16*16 mod 256 = 0
		// (first conjunct), and 16 > 10 (second) -- REALIZABLE.
		REQUIRE(!bv_widening);
		tref fm_off = tau_api::get_formula(spec).value_or(nullptr);
		REQUIRE(fm_off != nullptr);
		CHECK(tau_api::realizable(fm_off).value_or(false));

		// Exact (bv_widening on, set before parsing): the equality is now
		// extended to W = 16 and compared EXACTLY (not mod 256). As an
		// unsigned integer over o1's declared domain [0,255] (o1's
		// declared width is its own range constraint regardless of
		// widening -- variables inside arithmetic keep their declared
		// sort), o1*o1 computed exactly (never
		// overflowing 16 bits, since 255*255 = 65025 < 65536) equals 0
		// if and only if o1 = 0. The second conjunct demands o1 > 10, so
		// no single value of o1[t] can satisfy both conjuncts at once --
		// UNREALIZABLE.
		bv_widening_scope widen;
		tref fm_on = tau_api::get_formula(spec).value_or(nullptr);
		REQUIRE(fm_on != nullptr);
		CHECK(!tau_api::realizable(fm_on).value_or(false));
	}

	// The REVERSE-direction temporal sentinel, and the discriminating
	// end-to-end case for the Critical folded-constant idempotency finding
	// (the two unit re-application tests above pin the same bug at the
	// widen_atom level; this one pins what it costs a user).
	//
	// Both atoms that matter here carry a folded constant leaf after
	// widening -- `{2}:bv[16]` and `{250}:bv[16]`, their casts eaten by
	// bv_term_cast -- so under the pre-fix guard the multiply atom is
	// re-widened on every re-entry into normalization (16 -> 32 -> 64 ...),
	// and re-entry through api::realizable is plentiful: normalize_formula,
	// then is_tau_formula_sat's own normalize_with_temp_simp, then a
	// normalize_non_temp per step of the continuation/fixpoint search. Once
	// the escalation passes bv_max_width the pass returns nullptr, and
	// is_tau_formula_sat's conservative fallback answers "not sat" -- i.e.
	// UNREALIZABLE, the exact opposite of the right answer, and
	// indistinguishable from a real verdict without reading the log.
	//
	// bv_max_width is capped at 20 for the case: it is NOT what makes the
	// test discriminating (with the default 1024 the pre-fix escalation
	// still ends at the cap, just seven re-widenings later, having asked
	// cvc5 to reason about 1024-bit multiplies on the way). It only makes
	// the failure land on the FIRST re-entry (32 > 20), so the test stays
	// fast and deterministic instead of depending on how many times the
	// pipeline happens to re-normalize. With the fix, W stays 16 forever
	// and the cap is never approached.
	TEST_CASE("temporal (reverse direction): exact product clears a threshold modular wrapping cannot") {
		definitions<node_t>::instance().clear();
		// Fresh stream name o2 (see the o1 note above for why it is
		// cleared first and why no stream declaration is needed).
		const char* spec =
			"always (o2[t]:bv[8] >= { 128 }:bv[8] "
			"&& o2[t]:bv[8] <= { 200 }:bv[8] "
			"&& o2[t]:bv[8] * { 2 }:bv[8] >= { 250 }:bv[8])";
		// The first two conjuncts pin o2[t] into [128, 200] and are
		// identical under both modes (needed_width = max(8,8) = 8, already
		// the base width). The third is the discriminating one: the LHS is
		// a compound multiply (needed_width = 8 + 8 = 16) against a plain
		// constant, so it takes the "Comparisons" rule -- both sides
		// zero-extended to W = 16, compared exactly.
		//
		// Modular (bv_widening off): for o2 in [128, 200], 2*o2 is in
		// [256, 400] and therefore ALWAYS wraps: 2*o2 mod 256 = 2*o2 - 256
		// lands in [0, 144], never >= 250. No value of o2[t] satisfies all
		// three conjuncts -- UNREALIZABLE.
		REQUIRE(!bv_widening);
		tref fm_off = tau_api::get_formula(spec).value_or(nullptr);
		REQUIRE(fm_off != nullptr);
		CHECK(!tau_api::realizable(fm_off).value_or(false));

		// Exact (bv_widening on, set before parsing): 2*o2 is computed at
		// W = 16 and never wraps, so it is in [256, 400] for the whole
		// pinned range -- every one of those values is >= 250, and e.g.
		// o2[t] = 128 satisfies all three conjuncts at every time step --
		// REALIZABLE.
		bv_widening_scope widen;
		bv_max_width_scope cap(20);
		tref fm_on = tau_api::get_formula(spec).value_or(nullptr);
		REQUIRE(fm_on != nullptr);
		CHECK(tau_api::realizable(fm_on).value_or(false));
	}
}

// ---------------------------------------------------------------------------
// Mixed shapes, end to end: comparisons, equalities and inequalities over
// combinations of the arithmetic, shift, bitwise and min/max operators,
// decided by cvc5 under both flag states. Each case pins its operands with
// equality conjuncts (`x = {16}:bv[8] && ...`), which keeps them genuine
// variables the tree can never constant-fold, so the modular and the exact
// answer differ purely because of the widening -- and the expected values
// are worked out by hand in each comment.
// ---------------------------------------------------------------------------

namespace {

// Decides `s` under the CURRENT flag state, through the same direct
// widen-then-cvc5 route the end-to-end suite above uses: with bv_widening on
// the tree is elaborated first; with it off it is handed to cvc5 as parsed
// (widen_bv_arithmetic would be a pass-through anyway).
bool sat_now(const std::string& s) {
	tref fm = parse_wff_or_fail(s);
	tref ready = bv_widening ? widen_bv_arithmetic<node_t>(fm).value_or(nullptr) : fm;
	REQUIRE(ready != nullptr);
	INFO("formula: " << tree<node_t>::get(ready).to_str());
	// an undecided question is neither answer
	auto status = bv_status<node_t>(ready);
	REQUIRE(status.has_value());
	REQUIRE(*status != bv_sat_status::unknown);
	return *status == bv_sat_status::sat;
}

// Runs `s` once with bv_widening off and once with it on -- re-parsing under
// each flag state, since the fit-gated constant folding reads the flag at
// construction time -- and returns {modular, exact}.
std::pair<bool, bool> sat_both(const std::string& s) {
	REQUIRE(!bv_widening);
	const bool modular = sat_now(s);
	bv_widening_scope widen;
	const bool exact = sat_now(s);
	return { modular, exact };
}

const std::pair<bool, bool> modular_only = { true, false };
const std::pair<bool, bool> exact_only = { false, true };
const std::pair<bool, bool> both = { true, true };

} // namespace

TEST_SUITE("bv widening - mixed shapes end-to-end (cvc5)") {

	TEST_CASE("mul under add, strict comparison: x*y + z > 250") {
		// exact (W = 17): 256 + 10 = 266 > 250; modular: 0 + 10 = 10.
		CHECK(sat_both("ex x ex y ex z (x = { 16 }:bv[8] && y = { 16 }:bv[8] "
			"&& z = { 10 }:bv[8] && x * y + z > { 250 }:bv[8])") == exact_only);
	}

	TEST_CASE("add against mul, both-compound equality: x + y = z * w") {
		// modular: 200 + 100 = 300 mod 256 = 44 and 44 * 1 = 44, equal;
		// exact (W = 16): 300 vs 44, not equal.
		CHECK(sat_both("ex x ex y ex z ex w (x = { 200 }:bv[8] && y = { 100 }:bv[8] "
			"&& z = { 44 }:bv[8] && w = { 1 }:bv[8] && x + y = z * w)")
			== modular_only);
	}

	TEST_CASE("plain assignment keeps the modular result: o = x*y stores 0") {
		// The truncating cast makes an assignment of a bare product mean
		// exactly what it means in the default mode -- 256 cut back to 8
		// bits is 0 either way (the README's `o1[t] = i1[t] + i2[t]`
		// promise, for `*`).
		CHECK(sat_both("ex x ex y ex o (x = { 16 }:bv[8] && y = { 16 }:bv[8] "
			"&& o:bv[8] = x * y && o = { 0 }:bv[8])") == both);
	}

	TEST_CASE("assignment of a remainder: o = (x*y) % 7") {
		// exact: 256 % 7 = 4; modular: 0 % 7 = 0.
		CHECK(sat_both("ex x ex y ex o (x = { 16 }:bv[8] && y = { 16 }:bv[8] "
			"&& o:bv[8] = (x * y) % { 7 }:bv[8] && o = { 4 }:bv[8])")
			== exact_only);
	}

	TEST_CASE("quotient comparison: (x*y) / z >= 20") {
		// exact: 256 / 10 = 25 >= 20; modular: 0 / 10 = 0.
		CHECK(sat_both("ex x ex y ex z (x = { 16 }:bv[8] && y = { 16 }:bv[8] "
			"&& z = { 10 }:bv[8] && (x * y) / z >= { 20 }:bv[8])") == exact_only);
	}

	TEST_CASE("constant shift then add: (x << 2) + y > z") {
		// exact (shl 8 + 2 = 10, add 11): 400 + 10 = 410 > 200; modular:
		// 400 mod 256 = 144, 144 + 10 = 154, not > 200.
		CHECK(sat_both("ex x ex y ex z (x = { 100 }:bv[8] && y = { 10 }:bv[8] "
			"&& z = { 200 }:bv[8] && (x << { 2 }:bv[8]) + y > z)") == exact_only);
	}

	TEST_CASE("shift right of a product, assigned: z = (x*y) >> 4") {
		// exact: 256 >> 4 = 16, truncated losslessly; modular: 0 >> 4 = 0.
		CHECK(sat_both("ex x ex y ex z (x = { 16 }:bv[8] && y = { 16 }:bv[8] "
			"&& z:bv[8] = (x * y) >> { 4 }:bv[8] && z = { 16 }:bv[8])")
			== exact_only);
	}

	TEST_CASE("min against max: min(x*y, 200) < max(x + y, z)") {
		// exact (W = 16): min(256, 200) = 200, max(32, 100) = 100, so
		// 200 < 100 fails; modular: min(0, 200) = 0 < 100 holds.
		CHECK(sat_both("ex x ex y ex z (x = { 16 }:bv[8] && y = { 16 }:bv[8] "
			"&& z = { 100 }:bv[8] && min(x * y, { 200 }:bv[8]) < max(x + y, z))")
			== modular_only);
	}

	TEST_CASE("conjunction of a widened and an unwidened atom") {
		// x*y > z needs the exact 256 > 100; x + y <= k (32 <= 40) holds
		// in both modes, so the conjunction flips with the first atom.
		CHECK(sat_both("ex x ex y ex z ex k (x = { 16 }:bv[8] && y = { 16 }:bv[8] "
			"&& z = { 100 }:bv[8] && k = { 40 }:bv[8] && x * y > z && x + y <= k)")
			== exact_only);
	}

	TEST_CASE("disjunction: x*y <= 10 || x + y = 100") {
		// modular: 0 <= 10 already holds; exact: 256 <= 10 fails and
		// 32 = 100 fails in both, so nothing is left.
		CHECK(sat_both("ex x ex y (x = { 16 }:bv[8] && y = { 16 }:bv[8] "
			"&& (x * y <= { 10 }:bv[8] || x + y = { 100 }:bv[8]))") == modular_only);
	}

	TEST_CASE("bitwise or over a product: (x*y | z) > y") {
		// exact (or runs at W = 16): 256 | 1 = 257 > 16; modular: 0 | 1 =
		// 1, not > 16.
		CHECK(sat_both("ex x ex y ex z (x = { 16 }:bv[8] && y = { 16 }:bv[8] "
			"&& z = { 1 }:bv[8] && ((x * y) | z) > y)") == exact_only);
	}

	TEST_CASE("interval: x*y <= z <= k") {
		// The hooks widen the interval's three sides together, at the 16
		// bits of the product, and then split it. modular: 0 <= 200 <=
		// 250; exact: 256 <= 200 fails.
		CHECK(sat_both("ex x ex y ex z ex k (x = { 16 }:bv[8] && y = { 16 }:bv[8] "
			"&& z = { 200 }:bv[8] && k = { 250 }:bv[8] && x * y <= z <= k)")
			== modular_only);
	}

	TEST_CASE("both-compound inequality: x*y != z*k") {
		// exact: 256 != 512; modular: both products wrap to 0.
		CHECK(sat_both("ex x ex y ex z ex k (x = { 16 }:bv[8] && y = { 16 }:bv[8] "
			"&& z = { 16 }:bv[8] && k = { 32 }:bv[8] && x * y != z * k)")
			== exact_only);
	}

	TEST_CASE("three-level assignment: o = min(x*y + z, 250)") {
		// mul 16, add 17, min 17: exact min(266, 250) = 250, truncated
		// losslessly; modular min(0 + 10, 250) = 10.
		CHECK(sat_both("ex x ex y ex z ex o (x = { 16 }:bv[8] && y = { 16 }:bv[8] "
			"&& z = { 10 }:bv[8] && o:bv[8] = min(x * y + z, { 250 }:bv[8]) "
			"&& o = { 250 }:bv[8])") == exact_only);
	}

	TEST_CASE("a user cast pins the default semantics inside a widened atom") {
		// (bv[8]) (x*y) is a boundary: the product inside it wraps to 0 in
		// BOTH modes, so 0 + 10 <= 20 holds either way ...
		CHECK(sat_both("ex x ex y ex z (x = { 16 }:bv[8] && y = { 16 }:bv[8] "
			"&& z = { 10 }:bv[8] && ((bv[8]) (x * y)) + z <= { 20 }:bv[8])")
			== both);
		// ... while the same atom without the cast is exact: 266 <= 20
		// fails.
		CHECK(sat_both("ex x ex y ex z (x = { 16 }:bv[8] && y = { 16 }:bv[8] "
			"&& z = { 10 }:bv[8] && x * y + z <= { 20 }:bv[8])") == modular_only);
	}

	TEST_CASE("validity: all x (x*x >= x) holds exactly, not modularly") {
		// Over the naturals x*x >= x for every x; at 8 bits x = 16 gives
		// 0 >= 16. The quantified atom goes through the same route.
		REQUIRE(!bv_widening);
		CHECK(bv_invalid<node_t>(parse_wff_or_fail("all x (x:bv[8] * x >= x)")));
		bv_widening_scope widen;
		tref widened = widen_bv_arithmetic<node_t>(parse_wff_or_fail("all x (x:bv[8] * x >= x)")).value_or(nullptr);
		REQUIRE(widened != nullptr);
		CHECK(bv_valid<node_t>(widened));
	}
}

// ---------------------------------------------------------------------------
// D4 cap propagation through the remaining guarded entry points. Every call
// site the branch guarded answers the SAME way when the cap is exceeded: a
// conservative negative (false / nullopt / nullptr), never a crash. Each case
// drives the identical violation -- x*y at bv[8] needs W = 16 > 12 -- through
// one public predicate; the LOG_ERROR lines they print are expected noise,
// exactly as in the "cap exceeded" cases above. f1/f2 are deliberately
// different formulas: an implication or equivalence of a formula with itself
// folds to T at construction and never reaches the widening pass.
// ---------------------------------------------------------------------------

// normalize is an entry point of its own (is_tau_impl, are_tau_equivalent,
// ltl_explain and the fixed point steps call it directly), so it widens
// before it eliminates: substituting x = 6 into x + 12 = 1 + y folds 18 to
// 2 modulo 2^4 and leaves y = 1, while the exact sum 18 = 1 + y has no
// 4-bit y.
TEST_SUITE("bv widening - normalize widens before eliminating") {

	TEST_CASE("normalize substitutes into the widened atom") {
		bv_widening_scope widen;
		tref fm = parse_wff_or_fail("y:bv[4] = {1}:bv[4] && ex x (x:bv[4] + {12}:bv[4] "
			"= {1}:bv[4] + y:bv[4] && x:bv[4] = {6}:bv[4])");
		auto nf = normalize<node_t>(fm);
		REQUIRE(nf.has_value());
		CHECK(tree<node_t>::get(nf.value()).equals_F());
	}

	TEST_CASE("is_tau_impl and are_tau_equivalent read the widened atom") {
		bv_widening_scope widen;
		tref f1 = parse_wff_or_fail("ex x (x:bv[4] + {12}:bv[4] = {1}:bv[4] + y:bv[4] "
			"&& x:bv[4] = {6}:bv[4])");
		tref f2 = parse_wff_or_fail("y:bv[4] = {0}:bv[4]");
		CHECK(is_tau_impl<node_t>(f1, f2).value_or(false));
		tref f3 = parse_wff_or_fail("ex x (x:bv[4] + {13}:bv[4] = {1}:bv[4] + y:bv[4] "
			"&& x:bv[4] = {6}:bv[4])");
		CHECK(are_tau_equivalent<node_t>(f1, f3).value_or(false));
	}
}

TEST_SUITE("bv widening - D4 cap propagation through the guarded entry points") {

	TEST_CASE("is_non_temp_nso_satisfiable and is_non_temp_nso_unsat answer false") {
		bv_widening_scope widen;
		bv_max_width_scope cap(12);
		tref fm = parse_wff_or_fail("o:bv[8] = x * y");
		CHECK(!is_non_temp_nso_satisfiable<node_t>(fm).value_or(false));
		CHECK(!is_non_temp_nso_unsat<node_t>(fm).value_or(false));
	}

	TEST_CASE("is_nso_impl and are_nso_equivalent report the cap") {
		bv_widening_scope widen;
		bv_max_width_scope cap(12);
		tref f1 = parse_wff_or_fail("o:bv[8] = x * y");
		tref f2 = parse_wff_or_fail("o:bv[8] = x + y");
		CHECK(!is_nso_impl<node_t>(f1, f2).value_or(false));
		auto eq = are_nso_equivalent<node_t>(f1, f2);
		CHECK(!eq.has_value());
		CHECK(eq.has_error());
	}

	TEST_CASE("are_bf_equal reports the cap") {
		bv_widening_scope widen;
		bv_max_width_scope cap(12);
		auto opts = tau::get_options{ .parse = { .start = tau::bf } };
		tref t1 = tree<node_t>::get("x:bv[8] * y:bv[8]", opts).value_or(nullptr);
		tref t2 = tree<node_t>::get("x:bv[8] + y:bv[8]", opts).value_or(nullptr);
		REQUIRE(t1 != nullptr);
		REQUIRE(t2 != nullptr);
		auto eq = are_bf_equal<node_t>(t1, t2);
		CHECK(!eq.has_value());
		CHECK(eq.has_error());
	}

	// The comparison with the first candidate is undecided under the cap,
	// the one with the second is decided equal: the answer is "equal",
	// whatever the first said. The candidates of a fixed point's classes
	// are pairwise different, so one decided equal settles the class.
	TEST_CASE("is_bf_same_to_any_of passes an undecided comparison to an equal one") {
		bv_widening_scope widen;
		bv_max_width_scope cap(12);
		auto opts = tau::get_options{ .parse = { .start = tau::bf } };
		tref t1 = tree<node_t>::get("x:bv[8] * y:bv[8]", opts).value_or(nullptr);
		tref t2 = tree<node_t>::get("x:bv[8] + y:bv[8]", opts).value_or(nullptr);
		REQUIRE(t1 != nullptr);
		REQUIRE(t2 != nullptr);
		trefs previous{ t2, t1 };
		auto same = is_bf_same_to_any_of<node_t>(t1, previous);
		REQUIRE(same.has_value());
		CHECK(same.value());
		trefs undecided_only{ t2 };
		auto open = is_bf_same_to_any_of<node_t>(t1, undecided_only);
		CHECK(!open.has_value());
		CHECK(open.has_error());
	}

	TEST_CASE("is_nso_equivalent_to_any_of passes an undecided comparison to an equivalent one") {
		bv_widening_scope widen;
		bv_max_width_scope cap(12);
		tref f1 = parse_wff_or_fail("o:bv[8] = x * y");
		tref f2 = parse_wff_or_fail("o:bv[8] = x + y");
		trefs previous{ f2, f1 };
		auto same = is_nso_equivalent_to_any_of<node_t>(f1, previous);
		REQUIRE(same.has_value());
		CHECK(same.value());
	}

	// z = 0 is equivalent to z = 0 || (z = 0 && o = x * y), and the cap
	// stops the normalization of every implication between them. The
	// equivalence is undecided, which is no "not equivalent": z = 0 is no
	// splitter of the formula, and was taken as one. The candidate is not
	// taken, and the search goes on (it ends with a splitter it decided, or
	// with the bad splitter); why it was not taken stays in the report.
	TEST_CASE("is_splitter takes no candidate whose equivalence is undecided") {
		bv_widening_scope widen;
		bv_max_width_scope cap(12);
		tref fm = parse_wff_or_fail(
			"z:bv[8] = 0 || (z:bv[8] = 0 && o:bv[8] = x * y)");
		tref s = parse_wff_or_fail("z:bv[8] = 0");
		REQUIRE(tau::get(fm) != tau::get(s));
		auto r = is_splitter<bas_pack>(fm, s);
		REQUIRE(r.has_value());
		CHECK_FALSE(r.value());
		// the undecided equivalence, kept as a warning of the candidate
		CHECK(report_has_code(r.report(), code::warning));
	}

	TEST_CASE("is_tau_impl and are_tau_equivalent answer false") {
		bv_widening_scope widen;
		bv_max_width_scope cap(12);
		tref f1 = parse_wff_or_fail("o:bv[8] = x * y");
		tref f2 = parse_wff_or_fail("o:bv[8] = x + y");
		CHECK(!is_tau_impl<node_t>(f1, f2).value_or(false));
		CHECK(!are_tau_equivalent<node_t>(f1, f2).value_or(false));
	}

	TEST_CASE("solve reports an error and no solution") {
		bv_widening_scope widen;
		bv_max_width_scope cap(12);
		tref fm = parse_wff_or_fail("o:bv[8] = x * y");
		auto sol = solve<node_t>(fm, solver_options{});
		CHECK(sol.has_error());
		CHECK(!sol.has_value());
	}

	TEST_CASE("simp_tau_unsat_valid propagates nullptr, normalizer reports the cap error") {
		bv_widening_scope widen;
		bv_max_width_scope cap(12);
		tref fm = parse_wff_or_fail("o:bv[8] = x * y");
		CHECK(simp_tau_unsat_valid<node_t>(fm).value_or(nullptr) == nullptr);
		CHECK(normalizer<node_t>(fm).has_error());
	}

	TEST_CASE("just under the cap still widens") {
		// The cap is inclusive: W = 16 with bv_max_width = 16 is allowed.
		bv_widening_scope widen;
		bv_max_width_scope cap(16);
		tref src = parse_wff_or_fail("x:bv[8] * y <= z");
		tref atom = find_atom(src, tau::bf_lteq);
		tref w = widen_atom<node_t>(atom).value_or(nullptr);
		REQUIRE(w != nullptr);
		CHECK(tree<node_t>::get(w).get_ba_type() == bv_type_id<node_t>(16));
	}
}

TEST_SUITE("bv widening - folds before the pass") {

	// While the formula is built, a fold that would change the width an
	// atom is computed at, or a value that depends on it, waits for the
	// pass (bv_widening_holds_folds): the pass decides the atom as written.

	TEST_CASE("a term exceeds its type when it needs more bits") {
		tref fits = parse_bf_or_fail("x:bv[8] & y:bv[8]");
		tref wide = parse_bf_or_fail("x:bv[8] + y:bv[8]");
		CHECK(!bv_widening_exceeds_type<node_t>(wide)); // widening off
		bv_widening_scope widen;
		CHECK(!bv_widening_exceeds_type<node_t>(fits));
		CHECK(bv_widening_exceeds_type<node_t>(wide));
		bv_widening_pass_scope pass;
		CHECK(!bv_widening_exceeds_type<node_t>(wide)); // in the pass
	}

	TEST_CASE("a closed shift amount is read as its value") {
		// hooks are off in widths_typed, so the sum stays a sum
		size_t m;
		CHECK(widths_typed("x:bv[8] << ({ 1 }:bv[8] + { 2 }:bv[8])", 8, m)
			== 11);
		CHECK(m == 11);
	}

	TEST_CASE("a closed amount whose value depends on the width grows none") {
		// 1 - 2 wraps at the width the atom runs at: no value of its own
		size_t m;
		CHECK(widths_typed("x:bv[8] << ({ 1 }:bv[8] - { 2 }:bv[8])", 8, m)
			== 8);
	}

	TEST_CASE("an atom left at its width gets the folds held while it was built") {
		bv_widening_scope widen;
		tref fm = parse_wff_or_fail("x:bv[8] | x:bv[8]' = y:bv[8]");
		CHECK(tau::get(fm).find_top(is<node_t, tau::bf_or>) != nullptr);
		tref wide = widen_bv_arithmetic<node_t>(fm).value_or(nullptr);
		REQUIRE(wide != nullptr);
		CHECK(tau::get(wide).find_top(is<node_t, tau::bf_or>) == nullptr);
		CHECK(widen_bv_arithmetic<node_t>(wide).value_or(nullptr) == wide);
	}

	TEST_CASE("x | x' is the top of the width the atom runs at") {
		// (x + x) needs 9 bits: x + x | (x + x)' is 511 > 255
		bv_widening_scope widen;
		tref fm = parse_wff_or_fail(
			"((x:bv[8] + x) | (x + x)') > { 255 }:bv[8]");
		CHECK(bv_valid<node_t>(
			widen_bv_arithmetic<node_t>(fm).value_or(nullptr)));
	}

	TEST_CASE("a comparison with the declared top compares the exact value") {
		bv_widening_scope widen;
		tref fm = parse_wff_or_fail("(x:bv[8] + y:bv[8]) > { 255 }:bv[8]");
		tref wide = widen_bv_arithmetic<node_t>(fm).value_or(nullptr);
		REQUIRE(wide != nullptr);
		CHECK(!tau::get(wide).equals_F());
		CHECK(bv_sat<node_t>(wide)); // x = 255, y = 1
	}

	TEST_CASE("a quotient by 0 is the largest value of the dividend's width") {
		bv_widening_scope widen;
		// 7 + 1 = 8 >= 1 for y = 0: the sum never wraps
		tref fm = parse_wff_or_fail(
			"(x:bv[3] / y:bv[3]) + { 1 }:bv[3] >= { 1 }:bv[3]");
		tref wide = widen_bv_arithmetic<node_t>(fm).value_or(nullptr);
		REQUIRE(wide != nullptr);
		CHECK(tau::get(wide).find_top(is<node_t, tau::bf_min>) != nullptr);
		CHECK(bv_valid<node_t>(wide));
	}

	TEST_CASE("a fixed variable gives the verdict of the constant") {
		// ({200} + {0}) - {201} wraps at W = 9, to 511, as with x = 0
		bv_widening_scope widen;
		tref ground = parse_wff_or_fail(
			"({ 200 }:bv[8] + { 0 }:bv[8]) - { 201 }:bv[8] = { 255 }:bv[8]");
		tref fixed = parse_wff_or_fail(
			"x:bv[8] = { 0 }:bv[8] && ({ 200 }:bv[8] + x) - { 201 }:bv[8] = { 255 }:bv[8]");
		CHECK(bv_unsat<node_t>(
			widen_bv_arithmetic<node_t>(ground).value_or(nullptr)));
		CHECK(bv_unsat<node_t>(
			widen_bv_arithmetic<node_t>(fixed).value_or(nullptr)));
	}
}
