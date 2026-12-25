// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for the bitvector BA construction-time hooks in
// src/boolean_algebras/bv_ba_hooks.tmpl.h.
//
// Coverage measurement (2026-08-01) showed 214 of 519 lines in that file cold,
// concentrated in two areas that no existing test reached:
//
//  1. The eight comparison hooks (wff_bv_lt/nlt/lteq/nlteq/gt/ngt/gteq/ngteq)
//     and the `compare_bv_consts` helper they all share -- the helper was 5/5
//     lines uncovered, i.e. entirely untested. These hooks only fire when BOTH
//     operands are bitvector constants; every pre-existing test put a variable
//     on at least one side (`X:bv[16] >= X`, `x:bv[8] < y:bv[8]`), so the
//     constant-folding path never ran.
//
//  2. The arms of term_add/sub/mul/div/mod/shr/shl that take the BA top element
//     `1:bv[N]` (all ones) or bottom element `0:bv[N]` as an *operand*.
//     tests/integration/test_integration-bv_hooks.cpp exercises these operators
//     thoroughly with concrete `{N}:bv[8]` constants, and uses `1:bv[8]` /
//     `0:bv[8]` only as *expected* values -- never as inputs.
//
// Expected values below are computed independently from bitvector semantics
// (width-8 unsigned, wrapping mod 256, top element = 255) rather than read off
// the implementation, so a mismatch indicates a real defect rather than a
// stale expectation.

#include "test_init.h"
#include "test_tau_helpers.h"

#include "boolean_algebras/bv/bv_ba.h"
#include "boolean_algebras/bv/heuristics/bv_widening.h"

using tau_api = api<node_t>;


namespace {

// Parses a well-formed formula; used for the comparison hooks, which are
// dispatched from the wff-level hooks in src/hooks.tmpl.h.
tref wff(const std::string& sample) {
	auto r = tau_api::get_formula(sample);
	if (!r.has_value()) TAU_LOG_ERROR << "wff parsing failed for: " << sample;
	REQUIRE(r.has_value());
	return r.value();
}

} // namespace

// ---------------------------------------------------------------------------
// compare_bv_consts + the eight comparison hooks
// ---------------------------------------------------------------------------

TEST_SUITE("bv comparison hooks: constant folding") {

	// compare_bv_consts compares the base-2 strings from
	// cvc5's getBitVectorValue(2). That is only equivalent to unsigned
	// numeric comparison if the strings are zero-padded to the full width:
	// unpadded, "1010" (10) would compare LESS than "11" (3). These two
	// cases pin that down.
	TEST_CASE("comparison is by value, not by unpadded bit-string length") {
		CHECK(wff("{3}:bv[8] < {10}:bv[8]") == wff("T"));
		CHECK(wff("{10}:bv[8] < {3}:bv[8]") == wff("F"));
	}

	// 200 as a signed 8-bit value is -56, which would be < 100.
	// Bitvector comparison must be unsigned.
	TEST_CASE("comparison is unsigned across the sign bit") {
		CHECK(wff("{200}:bv[8] < {100}:bv[8]") == wff("F"));
		CHECK(wff("{100}:bv[8] < {200}:bv[8]") == wff("T"));
		CHECK(wff("{254}:bv[8] > {253}:bv[8]") == wff("T"));
	}

	// An all-ones literal is canonicalized to the BA top element, so it is a
	// bf_t node rather than a ba_constant.
	TEST_CASE("an all-ones literal is the top element") {
		CHECK(parse_bf_or_fail("{255}:bv[8]") == parse_bf_or_fail("1:bv[8]"));
		CHECK(parse_bf_or_fail("{15}:bv[4]") == parse_bf_or_fail("1:bv[4]"));
	}

	// A top- or bottom-element operand is the greatest or the least value of
	// the other operand's width, so the comparison folds as the arithmetic
	// hooks (term_add etc.) fold such an operand.
	TEST_CASE("top/bottom element operands are folded by comparisons") {
		CHECK(wff("1:bv[8] > {254}:bv[8]") == wff("T"));
		CHECK(wff("{254}:bv[8] < 1:bv[8]") == wff("T"));
		// The hook leaves `{254}' = 0`, which the merge of constants decides.
		CHECK(fuse_constants<node_t>(wff("{254}:bv[8] >= 1:bv[8]"))
			== wff("F"));
		CHECK(wff("0:bv[8] < {1}:bv[8]") == wff("T"));
		CHECK(wff("{1}:bv[8] > 0:bv[8]") == wff("T"));
		CHECK(wff("{1}:bv[8] !> 0:bv[8]") == wff("F"));
		CHECK(wff("1:bv[8] > {255}:bv[8]") == wff("F"));
		CHECK(wff("0:bv[8] < {3}:bv[8]") == wff("T"));
		CHECK(wff("{3}:bv[8] <= 0:bv[8]") == wff("F"));
	}

	TEST_CASE("less than") {
		CHECK(wff("{10}:bv[8] < {20}:bv[8]") == wff("T"));
		CHECK(wff("{20}:bv[8] < {10}:bv[8]") == wff("F"));
	}

	TEST_CASE("not less than") {
		CHECK(wff("{10}:bv[8] !< {20}:bv[8]") == wff("F"));
		CHECK(wff("{20}:bv[8] !< {10}:bv[8]") == wff("T"));
	}

	TEST_CASE("less or equal") {
		CHECK(wff("{10}:bv[8] <= {20}:bv[8]") == wff("T"));
		CHECK(wff("{20}:bv[8] <= {10}:bv[8]") == wff("F"));
	}

	TEST_CASE("not less or equal") {
		CHECK(wff("{10}:bv[8] !<= {20}:bv[8]") == wff("F"));
		CHECK(wff("{20}:bv[8] !<= {10}:bv[8]") == wff("T"));
	}

	TEST_CASE("greater than") {
		CHECK(wff("{20}:bv[8] > {10}:bv[8]") == wff("T"));
		CHECK(wff("{10}:bv[8] > {20}:bv[8]") == wff("F"));
	}

	TEST_CASE("not greater than") {
		CHECK(wff("{20}:bv[8] !> {10}:bv[8]") == wff("F"));
		CHECK(wff("{10}:bv[8] !> {20}:bv[8]") == wff("T"));
	}

	TEST_CASE("greater or equal") {
		CHECK(wff("{20}:bv[8] >= {10}:bv[8]") == wff("T"));
		CHECK(wff("{10}:bv[8] >= {20}:bv[8]") == wff("F"));
	}

	TEST_CASE("not greater or equal") {
		CHECK(wff("{20}:bv[8] !>= {10}:bv[8]") == wff("F"));
		CHECK(wff("{10}:bv[8] !>= {20}:bv[8]") == wff("T"));
	}

	// The comparison hooks require both operands to share one bv type; a
	// variable operand must leave the comparison unfolded.
	TEST_CASE("a variable operand is not folded") {
		CHECK(wff("x:bv[8] < {20}:bv[8]") != wff("T"));
		CHECK(wff("x:bv[8] < {20}:bv[8]") != wff("F"));
	}
}

// ---------------------------------------------------------------------------
// Boolean operators over two constants
// ---------------------------------------------------------------------------

// The construction hooks keep a Boolean operator on two constants spelled.
// The zero/one tests, the comparison folds and the anti-prenex conversion
// read a bv constant only as a bit-vector value, so a merge must yield one.
TEST_SUITE("bv Boolean constant merges") {

	TEST_CASE("or, and and xor stay spelled when built") {
		CHECK(tau::get(parse_bf_or_fail("{2}:bv[8] | {4}:bv[8]")).child_is(tau::bf_or));
		CHECK(tau::get(parse_bf_or_fail("{2}:bv[8] & {6}:bv[8]")).child_is(tau::bf_and));
		CHECK(tau::get(parse_bf_or_fail("{1}:bv[8] ^ {2}:bv[8]")).child_is(tau::bf_xor));
	}

	TEST_CASE("or, and and xor fuse to the value") {
		CHECK(fuse_constants<node_t>(parse_bf_or_fail("{2}:bv[8] | {4}:bv[8]")) == parse_bf_or_fail("{6}:bv[8]"));
		CHECK(fuse_constants<node_t>(parse_bf_or_fail("{2}:bv[8] & {6}:bv[8]")) == parse_bf_or_fail("{2}:bv[8]"));
		CHECK(fuse_constants<node_t>(parse_bf_or_fail("{1}:bv[8] ^ {2}:bv[8]")) == parse_bf_or_fail("{3}:bv[8]"));
		CHECK(fuse_constants<node_t>(parse_bf_or_fail("({1}:bv[8] | {2}:bv[8]) & {6}:bv[8]")) == parse_bf_or_fail("{2}:bv[8]"));
	}

	TEST_CASE("a merge to the bottom or top element is that element") {
		CHECK(fuse_constants<node_t>(parse_bf_or_fail("{2}:bv[8] & {4}:bv[8]")) == parse_bf_or_fail("0:bv[8]"));
		CHECK(fuse_constants<node_t>(parse_bf_or_fail("{1}:bv[2] | {2}:bv[2]")) == parse_bf_or_fail("1:bv[2]"));
	}

	TEST_CASE("a comparison over a merge folds once fused") {
		CHECK(fuse_constants<node_t>(wff("({2}:bv[8] | {4}:bv[8]) < {7}:bv[8]")) == wff("T"));
		CHECK(fuse_constants<node_t>(wff("({2}:bv[8] | {4}:bv[8]) > {7}:bv[8]")) == wff("F"));
	}
}

// ---------------------------------------------------------------------------
// Arithmetic with the BA top element `1:bv[8]` (= 255) and bottom `0:bv[8]`
// ---------------------------------------------------------------------------

TEST_SUITE("bv term_add: top element operands") {

	TEST_CASE("1 + X") {                       // 255 + 10 = 265 -> 9
		CHECK(parse_bf_or_fail("1:bv[8] + {10}:bv[8]") == parse_bf_or_fail("{9}:bv[8]"));
	}

	TEST_CASE("1 + 1") {                       // 255 + 255 = 510 -> 254
		CHECK(parse_bf_or_fail("1:bv[8] + 1:bv[8]") == parse_bf_or_fail("{254}:bv[8]"));
	}
}

TEST_SUITE("bv term_sub: top and bottom element operands") {

	TEST_CASE("1 - X") {                       // 255 - 10 = 245
		CHECK(parse_bf_or_fail("1:bv[8] - {10}:bv[8]") == parse_bf_or_fail("{245}:bv[8]"));
	}

	TEST_CASE("1 - 1") {                       // folds to the bottom element
		CHECK(parse_bf_or_fail("1:bv[8] - 1:bv[8]") == parse_bf_or_fail("0:bv[8]"));
	}

	TEST_CASE("0 - 1") {                       // 0 - 255 = -255 -> 1
		CHECK(parse_bf_or_fail("0:bv[8] - 1:bv[8]") == parse_bf_or_fail("{1}:bv[8]"));
	}

	TEST_CASE("X - 1") {                       // 10 - 255 = -245 -> 11
		CHECK(parse_bf_or_fail("{10}:bv[8] - 1:bv[8]") == parse_bf_or_fail("{11}:bv[8]"));
	}

	// The bf_neg arm: a complemented constant as the left operand.
	// ~5 = 250 at width 8.
	TEST_CASE("{c}' - 1") {                    // 250 - 255 = -5 -> 251
		CHECK(parse_bf_or_fail("{5}:bv[8]' - 1:bv[8]") == parse_bf_or_fail("{251}:bv[8]"));
	}

	TEST_CASE("{c}' - 0") {                    // 250 - 0 = 250
		CHECK(parse_bf_or_fail("{5}:bv[8]' - 0:bv[8]") == parse_bf_or_fail("{250}:bv[8]"));
	}
}

TEST_SUITE("bv term_mul: top element operands") {

	TEST_CASE("1 * X") {                       // 255 * 10 = 2550 -> 246
		CHECK(parse_bf_or_fail("1:bv[8] * {10}:bv[8]") == parse_bf_or_fail("{246}:bv[8]"));
	}

	TEST_CASE("1 * 1") {                       // 255 * 255 = 65025 -> 1
		CHECK(parse_bf_or_fail("1:bv[8] * 1:bv[8]") == parse_bf_or_fail("{1}:bv[8]"));
	}

	TEST_CASE("X * 1") {                       // 10 * 255 = 2550 -> 246
		CHECK(parse_bf_or_fail("{10}:bv[8] * 1:bv[8]") == parse_bf_or_fail("{246}:bv[8]"));
	}
}

TEST_SUITE("bv term_div: top and bottom element operands") {

	TEST_CASE("1 / X") {                       // 255 / 10 = 25
		CHECK(parse_bf_or_fail("1:bv[8] / {10}:bv[8]") == parse_bf_or_fail("{25}:bv[8]"));
	}

	TEST_CASE("1 / 1") {                       // 255 / 255 = 1
		CHECK(parse_bf_or_fail("1:bv[8] / 1:bv[8]") == parse_bf_or_fail("{1}:bv[8]"));
	}

	TEST_CASE("1 / 0 is the top element") {    // division by zero -> all ones
		CHECK(parse_bf_or_fail("1:bv[8] / 0:bv[8]") == parse_bf_or_fail("1:bv[8]"));
	}

	TEST_CASE("X / 1") {                       // 10 / 255 = 0
		CHECK(parse_bf_or_fail("{10}:bv[8] / 1:bv[8]") == parse_bf_or_fail("0:bv[8]"));
	}
}

// SMT-LIB defines bvudiv(x, 0) = all ones, so `X / X` is 1 only for X != 0
// and is the top element for X = 0. A rewrite of `X / X` to the value 1
// therefore cannot fire on anything that may be zero.
TEST_SUITE("bv term_div: X / X") {

	TEST_CASE("a variable divided by itself is not folded to one") {
		CHECK(parse_bf_or_fail("x:bv[8] / x:bv[8]") != parse_bf_or_fail("{1}:bv[8]"));
		// nor to anything else: it stays the unevaluated division
		CHECK(parse_bf_or_fail("x:bv[8] / x:bv[8]") != parse_bf_or_fail("0:bv[8]"));
		CHECK(parse_bf_or_fail("x:bv[8] / x:bv[8]") != parse_bf_or_fail("1:bv[8]"));
	}

	TEST_CASE("{0} / {0} is the top element") {
		CHECK(parse_bf_or_fail("{0}:bv[8] / {0}:bv[8]") == parse_bf_or_fail("1:bv[8]"));
	}

	TEST_CASE("a nonzero constant divided by itself is one") {
		CHECK(parse_bf_or_fail("{5}:bv[8] / {5}:bv[8]") == parse_bf_or_fail("{1}:bv[8]"));
		CHECK(parse_bf_or_fail("{200}:bv[8] / {200}:bv[8]") == parse_bf_or_fail("{1}:bv[8]"));
	}
}

// Same class as `X / X`: bvudiv(0, 0) is all ones, not zero, so `0 / X` folds
// to zero only when the divisor is known to be nonzero. An all-zeros literal
// is canonicalised to the bottom element, so any surviving bv `ba_constant`
// divisor is nonzero; a variable divisor is not.
TEST_SUITE("bv term_div: 0 / X") {

	TEST_CASE("zero divided by a variable is not folded") {
		CHECK(parse_bf_or_fail("0:bv[8] / x:bv[8]") != parse_bf_or_fail("0:bv[8]"));
		CHECK(parse_bf_or_fail("0:bv[8] / x:bv[8]") != parse_bf_or_fail("1:bv[8]"));
		CHECK(parse_bf_or_fail("0:bv[8] / x:bv[8]") != parse_bf_or_fail("{1}:bv[8]"));
		// `{0}` is the same node as the bottom element
		CHECK(parse_bf_or_fail("{0}:bv[8] / x:bv[8]") != parse_bf_or_fail("0:bv[8]"));
	}

	TEST_CASE("zero divided by a nonzero constant is zero") {
		CHECK(parse_bf_or_fail("0:bv[8] / {5}:bv[8]") == parse_bf_or_fail("0:bv[8]"));
		CHECK(parse_bf_or_fail("0:bv[8] / {1}:bv[8]") == parse_bf_or_fail("0:bv[8]"));
		// the top element (255) is nonzero too
		CHECK(parse_bf_or_fail("0:bv[8] / 1:bv[8]") == parse_bf_or_fail("0:bv[8]"));
	}

	TEST_CASE("0 / 0 is the top element") {
		CHECK(parse_bf_or_fail("0:bv[8] / 0:bv[8]") == parse_bf_or_fail("1:bv[8]"));
	}
}

TEST_SUITE("bv term_mod: top and bottom element operands") {

	TEST_CASE("1 % X") {                       // 255 % 10 = 5
		CHECK(parse_bf_or_fail("1:bv[8] % {10}:bv[8]") == parse_bf_or_fail("{5}:bv[8]"));
	}

	TEST_CASE("1 % 1 is zero") {
		CHECK(parse_bf_or_fail("1:bv[8] % 1:bv[8]") == parse_bf_or_fail("0:bv[8]"));
	}

	// BA1-13: the bf term `1` is the BA top (all-ones), and SMT-LIB
	// bvurem(x, 0) = x, so 1 % 0 is top -- consistent with X % 0 = X below.
	TEST_CASE("1 % 0 is the top element") {
		CHECK(parse_bf_or_fail("1:bv[8] % 0:bv[8]") == parse_bf_or_fail("1:bv[8]"));
		CHECK(parse_bf_or_fail("{255}:bv[8] % 0:bv[8]") == parse_bf_or_fail("1:bv[8]"));
	}

	TEST_CASE("X % 1") {                       // 10 % 255 = 10
		CHECK(parse_bf_or_fail("{10}:bv[8] % 1:bv[8]") == parse_bf_or_fail("{10}:bv[8]"));
	}
}

TEST_SUITE("bv term_shr: top and bottom element operands") {

	TEST_CASE("1 >> X") {                      // 255 >> 2 = 63
		CHECK(parse_bf_or_fail("1:bv[8] >> {2}:bv[8]") == parse_bf_or_fail("{63}:bv[8]"));
	}

	// Shifting by 255 is a shift of at least the width, which yields zero.
	TEST_CASE("1 >> 1 is zero") {
		CHECK(parse_bf_or_fail("1:bv[8] >> 1:bv[8]") == parse_bf_or_fail("0:bv[8]"));
	}

	TEST_CASE("0 >> X is zero") {
		CHECK(parse_bf_or_fail("0:bv[8] >> {2}:bv[8]") == parse_bf_or_fail("0:bv[8]"));
	}

	TEST_CASE("X >> 1 is zero") {
		CHECK(parse_bf_or_fail("{128}:bv[8] >> 1:bv[8]") == parse_bf_or_fail("0:bv[8]"));
	}
}

TEST_SUITE("bv term_shl: top and bottom element operands") {

	TEST_CASE("1 << X") {                      // 255 << 2 = 1020 -> 252
		CHECK(parse_bf_or_fail("1:bv[8] << {2}:bv[8]") == parse_bf_or_fail("{252}:bv[8]"));
	}

	TEST_CASE("1 << 1 is zero") {
		CHECK(parse_bf_or_fail("1:bv[8] << 1:bv[8]") == parse_bf_or_fail("0:bv[8]"));
	}

	TEST_CASE("0 << X is zero") {
		CHECK(parse_bf_or_fail("0:bv[8] << {2}:bv[8]") == parse_bf_or_fail("0:bv[8]"));
	}

	TEST_CASE("X << 1 is zero") {
		CHECK(parse_bf_or_fail("{1}:bv[8] << 1:bv[8]") == parse_bf_or_fail("0:bv[8]"));
	}
}

// ---------------------------------------------------------------------------
// A non-8-bit width, to confirm the width is read from the type rather than
// assumed. At width 4 the top element is 15.
// ---------------------------------------------------------------------------

TEST_SUITE("bv hooks: width is taken from the bv type") {

	TEST_CASE("top element at width 4 is 15") {
		CHECK(parse_bf_or_fail("1:bv[4] + {1}:bv[4]") == parse_bf_or_fail("0:bv[4]"));   // 15+1 = 16 -> 0
		CHECK(parse_bf_or_fail("1:bv[4] - {1}:bv[4]") == parse_bf_or_fail("{14}:bv[4]"));
		CHECK(parse_bf_or_fail("1:bv[4] / {5}:bv[4]") == parse_bf_or_fail("{3}:bv[4]")); // 15/5 = 3
	}

	TEST_CASE("comparison at width 16") {
		CHECK(wff("{300}:bv[16] > {299}:bv[16]") == wff("T"));
		CHECK(wff("{300}:bv[16] < {299}:bv[16]") == wff("F"));
	}
}

// ---------------------------------------------------------------------------
// Fall-through arms: a top-element operand paired with a NON-constant operand.
// Each hook's `case tau::bf_t:` arm requires the other operand to be a
// constant (or bf_t); when it is a variable the arm breaks out and the symbol
// is returned unfolded. These breaks were the last uncovered lines in the
// arithmetic hooks.
// ---------------------------------------------------------------------------

namespace {

// True if the folded term still mentions the variable, i.e. was left unfolded.
bool unfolded(const std::string& sample) {
	return tau::get(parse_bf_or_fail(sample)).to_str().find('x') != std::string::npos;
}

} // namespace

TEST_SUITE("bv hooks: top element with a variable operand is not folded") {

	TEST_CASE("addition") {
		CHECK(unfolded("1:bv[8] + x:bv[8]"));
	}

	TEST_CASE("subtraction") {
		CHECK(unfolded("1:bv[8] - x:bv[8]"));
		CHECK(unfolded("x:bv[8] - 1:bv[8]"));
	}

	TEST_CASE("division") {
		CHECK(unfolded("1:bv[8] / x:bv[8]"));
		CHECK(unfolded("x:bv[8] / 1:bv[8]"));
	}

	TEST_CASE("modulo") {
		CHECK(unfolded("1:bv[8] % x:bv[8]"));
		CHECK(unfolded("x:bv[8] % 1:bv[8]"));
	}

	TEST_CASE("shift right") {
		CHECK(unfolded("1:bv[8] >> x:bv[8]"));
		CHECK(unfolded("x:bv[8] >> 1:bv[8]"));
	}

	TEST_CASE("shift left") {
		CHECK(unfolded("1:bv[8] << x:bv[8]"));
		CHECK(unfolded("x:bv[8] << 1:bv[8]"));
	}
}

// The bottom-element-shifted-by-top-element arms of shr/shl.
TEST_SUITE("bv shifts: bottom element shifted by top element") {

	TEST_CASE("0 >> 1 is zero") {
		CHECK(parse_bf_or_fail("0:bv[8] >> 1:bv[8]") == parse_bf_or_fail("0:bv[8]"));
	}

	TEST_CASE("0 << 1 is zero") {
		CHECK(parse_bf_or_fail("0:bv[8] << 1:bv[8]") == parse_bf_or_fail("0:bv[8]"));
	}
}

// ---------------------------------------------------------------------------
// bv_term_cast operand forms
// ---------------------------------------------------------------------------

TEST_SUITE("bv_term_cast: operand forms") {

	// Regular constant and bf_t operands are already covered by
	// tests/unit/test_bv_ba-cast.cpp; these are the remaining forms.

	TEST_CASE("casting the bottom element yields zero at the target width") {
		CHECK(parse_bf_or_fail("((bv[16]) 0:bv[8])") == parse_bf_or_fail("0:bv[16]"));
	}

	TEST_CASE("casting a complemented variable is left unfolded") {
		CHECK(unfolded("((bv[16]) x:bv[8]')"));
	}

	// ~{const} at width 8: ~5 = 250, zero-extended to 16 bits stays 250.
	TEST_CASE("casting a complemented constant") {
		CHECK(parse_bf_or_fail("((bv[16]) {5}:bv[8]')") == parse_bf_or_fail("{250}:bv[16]"));
	}

	// bv_term_cast has arms for a bf_neg operand whose inner value is bf_t
	// (~all-ones) or bf_f (~zero). Those arms are UNREACHABLE through source
	// syntax: a complemented top/bottom element is already folded to the
	// opposite element at construction time, so by the time the cast hook
	// runs the operand is a plain bf_f/bf_t rather than a bf_neg. These two
	// assertions record why those lines stay uncovered, so the gap is a
	// documented dead branch rather than a missing test.
	TEST_CASE("complemented top/bottom elements fold before any cast") {
		CHECK(parse_bf_or_fail("1:bv[8]'") == parse_bf_or_fail("0:bv[8]"));
		CHECK(parse_bf_or_fail("0:bv[8]'") == parse_bf_or_fail("1:bv[8]"));
		// Hence the cast sees bf_f / bf_t, taking the earlier arms:
		CHECK(parse_bf_or_fail("((bv[16]) 1:bv[8]')") == parse_bf_or_fail("0:bv[16]"));
		CHECK(parse_bf_or_fail("((bv[16]) 0:bv[8]')") == parse_bf_or_fail("{255}:bv[16]"));
	}
}

// ---------------------------------------------------------------------------
// term_min / term_max
// ---------------------------------------------------------------------------

TEST_SUITE("bv term_min/term_max: constant folding") {

	TEST_CASE("min/max of two constants") {
		CHECK(parse_bf_or_fail("min({3}:bv[8], {10}:bv[8])") == parse_bf_or_fail("{3}:bv[8]"));
		CHECK(parse_bf_or_fail("max({3}:bv[8], {10}:bv[8])") == parse_bf_or_fail("{10}:bv[8]"));
	}

	// 200 as a signed 8-bit value would be -56, i.e. below 100; min/max
	// must compare unsigned like the comparison operators do.
	TEST_CASE("min/max are unsigned across the sign bit") {
		CHECK(parse_bf_or_fail("min({200}:bv[8], {100}:bv[8])") == parse_bf_or_fail("{100}:bv[8]"));
		CHECK(parse_bf_or_fail("max({200}:bv[8], {100}:bv[8])") == parse_bf_or_fail("{200}:bv[8]"));
	}

	// 1:bv[8] is the all-ones top element (the unsigned maximum) and
	// 0:bv[8] the bottom element (the minimum), so both are absorbing or
	// neutral for min/max on either side.
	TEST_CASE("top and bottom element operands") {
		CHECK(parse_bf_or_fail("min(1:bv[8], {5}:bv[8])") == parse_bf_or_fail("{5}:bv[8]"));
		CHECK(parse_bf_or_fail("min({5}:bv[8], 1:bv[8])") == parse_bf_or_fail("{5}:bv[8]"));
		CHECK(parse_bf_or_fail("max(1:bv[8], {5}:bv[8])") == parse_bf_or_fail("1:bv[8]"));
		CHECK(parse_bf_or_fail("max({5}:bv[8], 1:bv[8])") == parse_bf_or_fail("1:bv[8]"));
		CHECK(parse_bf_or_fail("min(0:bv[8], {5}:bv[8])") == parse_bf_or_fail("0:bv[8]"));
		CHECK(parse_bf_or_fail("min({5}:bv[8], 0:bv[8])") == parse_bf_or_fail("0:bv[8]"));
		CHECK(parse_bf_or_fail("max(0:bv[8], {5}:bv[8])") == parse_bf_or_fail("{5}:bv[8]"));
		CHECK(parse_bf_or_fail("max({5}:bv[8], 0:bv[8])") == parse_bf_or_fail("{5}:bv[8]"));
	}

	// The same identities with a variable operand, plus idempotence; these
	// fold structurally, without knowing the variable's value.
	TEST_CASE("variable operands fold against top, bottom and self") {
		CHECK(parse_bf_or_fail("min(x:bv[8], 0:bv[8])") == parse_bf_or_fail("0:bv[8]"));
		CHECK(parse_bf_or_fail("min(x:bv[8], 1:bv[8])") == parse_bf_or_fail("x:bv[8]"));
		CHECK(parse_bf_or_fail("max(x:bv[8], 0:bv[8])") == parse_bf_or_fail("x:bv[8]"));
		CHECK(parse_bf_or_fail("max(x:bv[8], 1:bv[8])") == parse_bf_or_fail("1:bv[8]"));
		CHECK(parse_bf_or_fail("min(x:bv[8], x:bv[8])") == parse_bf_or_fail("x:bv[8]"));
		CHECK(parse_bf_or_fail("max(x:bv[8], x:bv[8])") == parse_bf_or_fail("x:bv[8]"));
	}
}

// ---------------------------------------------------------------------------
// bv_widening: fit-gated constant folding.
//
// With bv_widening on, term_add/sub/mul/shl must decline to fold a constant
// operation whose exact result does not fit the operands' width -- the node
// is left symbolic (the operator survives) for the later elaboration pass to
// widen. With bv_widening off (the default), folding is bit-identical to
// today: it always happens, wrapping/truncating modularly.
//
// Every case that turns bv_widening on does so through bv_widening_scope
// (RAII), never by hand: parse_bf_or_fail() after the flag-flip REQUIREs its
// parse succeeded, and a REQUIRE failure unwinds the stack instead of
// falling through to a trailing manual reset -- which would otherwise leak
// bv_widening == true into every later test case in the binary. The
// destructor runs regardless of how the case exits, so the scope guard
// covers both the normal and the aborted path. Later tasks that add more
// bv_widening cases should reuse this guard rather than restoring by hand.
// ---------------------------------------------------------------------------

namespace {

// Sets bv_widening for the lifetime of the enclosing scope and restores
// whatever value it had before, even if the scope is exited by a REQUIRE
// failure (stack unwinding still runs destructors of already-constructed
// locals).
struct bv_widening_scope {
	bool prev;
	bv_widening_scope() : prev(bv_widening) { bv_widening = true; }
	~bv_widening_scope() { bv_widening = prev; }
};

} // namespace

TEST_SUITE("bv widening: fit-gated constant folding") {

	// Under bv_widening a constant sum, product or shift left takes more
	// bits than its operands, so it waits for the widening pass, whether or
	// not it fits (bv_widening_holds_folds); inside the pass it folds when
	// it fits and stays symbolic when it would wrap.

	TEST_CASE("add: a sum waits for the pass when bv_widening is on") {
		bv_widening_scope widen;
		tref fits = parse_bf_or_fail("{100}:bv[8] + {50}:bv[8]"); // 150 fits at bv[8]
		CHECK(tau::get(fits).find_top(is<node_t, tau::bf_add>) != nullptr);
		tref wraps = parse_bf_or_fail("{200}:bv[8] + {100}:bv[8]"); // 300 wraps to 44 at bv[8]
		CHECK(tau::get(wraps).find_top(is<node_t, tau::bf_add>) != nullptr);
	}

	// The body of a definition holds such a zero, as `0 >> a` leaves it for
	// a parameter a whose type the node does not hold.
	TEST_CASE("add: a zero without a type is kept and is no failure") {
		bv_widening_scope widen;
		(void)take_pending_report();
		tref src = tau::build_bf_add(tau::_0(bv_type_id<node_t>(8)),
			tau::_0(untyped_type_id<node_t>()));
		CHECK(tau::get(src).find_top(is<node_t, tau::bf_add>) != nullptr);
		CHECK(!take_pending_report().has_error());
	}

	TEST_CASE("add: in the pass a fit folds and a wrap is declined") {
		bv_widening_scope widen;
		bv_widening_pass_scope pass;
		CHECK(parse_bf_or_fail("{100}:bv[8] + {50}:bv[8]") == parse_bf_or_fail("{150}:bv[8]"));
		tref src = parse_bf_or_fail("{200}:bv[8] + {100}:bv[8]");
		CHECK(tau::get(src).find_top(is<node_t, tau::bf_add>) != nullptr);
	}

	TEST_CASE("add: x + 0 waits for the pass when bv_widening is on") {
		bv_widening_scope widen;
		tref src = parse_bf_or_fail("x:bv[8] + {0}:bv[8]"); // 9 bits, x 8
		CHECK(tau::get(src).find_top(is<node_t, tau::bf_add>) != nullptr);
	}

	TEST_CASE("add: wrap still folds modularly when bv_widening is off") {
		CHECK(parse_bf_or_fail("{200}:bv[8] + {100}:bv[8]") == parse_bf_or_fail("{44}:bv[8]"));
	}

	TEST_CASE("sub: underflow declined when bv_widening is on") {
		bv_widening_scope widen;
		tref src = parse_bf_or_fail("{200}:bv[8] - {201}:bv[8]"); // 200 - 201 underflows
		CHECK(tau::get(src).find_top(is<node_t, tau::bf_sub>) != nullptr);
	}

	TEST_CASE("sub: fit still folds when bv_widening is on") {
		// a difference takes no more bits than its operands
		bv_widening_scope widen;
		tref src = parse_bf_or_fail("{200}:bv[8] - {100}:bv[8]"); // 100, no underflow
		CHECK(tau::get(src).find_top(is<node_t, tau::bf_sub>) == nullptr);
		CHECK(src == parse_bf_or_fail("{100}:bv[8]"));
	}

	TEST_CASE("sub: underflow still folds modularly when bv_widening is off") {
		CHECK(parse_bf_or_fail("{200}:bv[8] - {201}:bv[8]") == parse_bf_or_fail("{255}:bv[8]"));
	}

	TEST_CASE("mul: a product waits for the pass when bv_widening is on") {
		bv_widening_scope widen;
		for (const char* p : { "{15}:bv[8] * {15}:bv[8]", "{16}:bv[8] * {16}:bv[8]",
			"{16}:bv[8] * {0}:bv[8]", "{0}:bv[8] * {16}:bv[8]" })
		{
			tref src = parse_bf_or_fail(p);
			CHECK(tau::get(src).find_top(is<node_t, tau::bf_mul>) != nullptr);
		}
	}

	TEST_CASE("mul: in the pass a fit and a zero factor fold, a wrap is declined") {
		bv_widening_scope widen;
		bv_widening_pass_scope pass;
		CHECK(parse_bf_or_fail("{15}:bv[8] * {15}:bv[8]") == parse_bf_or_fail("{225}:bv[8]"));
		CHECK(parse_bf_or_fail("{51}:bv[8] * {5}:bv[8]") == parse_bf_or_fail("1:bv[8]")); // 255 exactly
		CHECK(parse_bf_or_fail("{16}:bv[8] * {0}:bv[8]") == parse_bf_or_fail("0:bv[8]"));
		CHECK(parse_bf_or_fail("{0}:bv[8] * {16}:bv[8]") == parse_bf_or_fail("0:bv[8]"));
		tref src = parse_bf_or_fail("{128}:bv[8] * {2}:bv[8]"); // 256 wraps to 0
		CHECK(tau::get(src).find_top(is<node_t, tau::bf_mul>) != nullptr);
	}

	TEST_CASE("mul: wrap still folds modularly when bv_widening is off") {
		CHECK(parse_bf_or_fail("{16}:bv[8] * {16}:bv[8]") == parse_bf_or_fail("0:bv[8]"));
	}

	TEST_CASE("shl: a shift waits for the pass when bv_widening is on") {
		bv_widening_scope widen;
		tref src = parse_bf_or_fail("{1}:bv[8] << {2}:bv[8]"); // 4 fits at bv[8]
		CHECK(tau::get(src).find_top(is<node_t, tau::bf_shl>) != nullptr);
	}

	TEST_CASE("shl: in the pass a fit folds and a wrap is declined") {
		bv_widening_scope widen;
		bv_widening_pass_scope pass;
		CHECK(parse_bf_or_fail("{1}:bv[8] << {2}:bv[8]") == parse_bf_or_fail("{4}:bv[8]"));
		CHECK(parse_bf_or_fail("{1}:bv[8] << {7}:bv[8]") == parse_bf_or_fail("{128}:bv[8]"));
		tref src = parse_bf_or_fail("{1}:bv[8] << {8}:bv[8]"); // 256 wraps to 0
		CHECK(tau::get(src).find_top(is<node_t, tau::bf_shl>) != nullptr);
		src = parse_bf_or_fail("{129}:bv[8] << {1}:bv[8]"); // 258 wraps to 2
		CHECK(tau::get(src).find_top(is<node_t, tau::bf_shl>) != nullptr);
	}

	TEST_CASE("shl: wrap still folds modularly when bv_widening is off") {
		CHECK(parse_bf_or_fail("{129}:bv[8] << {1}:bv[8]") == parse_bf_or_fail("{2}:bv[8]"));
	}

	TEST_CASE("add: in the pass an exact fit at the top folds") {
		// 128 + 127 = 255 is bv[8]'s largest value: no overflow, so it
		// folds (to the canonical top element), while the top element
		// plus anything nonzero wraps and is declined -- the fit gate
		// reads the top element as the constant 255 it is.
		bv_widening_scope widen;
		bv_widening_pass_scope pass;
		CHECK(parse_bf_or_fail("{128}:bv[8] + {127}:bv[8]") == parse_bf_or_fail("1:bv[8]"));
		tref src = parse_bf_or_fail("1:bv[8] + {10}:bv[8]"); // 255 + 10 = 265 wraps to 9
		CHECK(tau::get(src).find_top(is<node_t, tau::bf_add>) != nullptr);
	}

	TEST_CASE("add: top plus X folds modularly when bv_widening is off") {
		const bool prev = bv_widening;
		bv_widening = false;
		CHECK(parse_bf_or_fail("1:bv[8] + {10}:bv[8]") == parse_bf_or_fail("{9}:bv[8]"));
		bv_widening = prev;
	}

	TEST_CASE("div, mod and shr are never gated: they cannot overflow") {
		bv_widening_scope widen;
		CHECK(parse_bf_or_fail("{200}:bv[8] / {3}:bv[8]") == parse_bf_or_fail("{66}:bv[8]"));
		CHECK(parse_bf_or_fail("{200}:bv[8] % {3}:bv[8]") == parse_bf_or_fail("{2}:bv[8]"));
		CHECK(parse_bf_or_fail("{200}:bv[8] >> {3}:bv[8]") == parse_bf_or_fail("{25}:bv[8]"));
	}

	TEST_CASE("div: x / 0 is the top only when x fits its type") {
		// a quotient by 0 is the largest value of the dividend's width
		bv_widening_scope widen;
		CHECK(parse_bf_or_fail("x:bv[8] / {0}:bv[8]") == parse_bf_or_fail("1:bv[8]"));
		tref src = parse_bf_or_fail("(x:bv[8] + y:bv[8]) / {0}:bv[8]"); // 9 bits
		CHECK(tau::get(src).find_top(is<node_t, tau::bf_div>) != nullptr);
	}
}

TEST_SUITE("bv widening: folds that depend on the width") {

	// A complement and the top element are those of the width the atom is
	// computed at, unknown until the pass; with widening off they fold.

	TEST_CASE("x | x' and x ^ x' wait for the pass when bv_widening is on") {
		bv_widening_scope widen;
		tref o = parse_bf_or_fail("x:bv[8] | x:bv[8]'");
		CHECK(tau::get(o).find_top(is<node_t, tau::bf_or>) != nullptr);
		tref x = parse_bf_or_fail("x:bv[8] ^ x:bv[8]'");
		CHECK(tau::get(x).find_top(is<node_t, tau::bf_xor>) != nullptr);
	}

	TEST_CASE("x | x' and x ^ x' fold in the pass and with widening off") {
		CHECK(parse_bf_or_fail("x:bv[8] | x:bv[8]'") == parse_bf_or_fail("1:bv[8]"));
		bv_widening_scope widen;
		bv_widening_pass_scope pass;
		CHECK(parse_bf_or_fail("x:bv[8] | x:bv[8]'") == parse_bf_or_fail("1:bv[8]"));
		CHECK(parse_bf_or_fail("x:bv[8] ^ x:bv[8]'") == parse_bf_or_fail("1:bv[8]"));
	}

	TEST_CASE("a complement of a constant waits for the pass") {
		bv_widening_scope widen;
		tref src = parse_bf_or_fail("{3}:bv[8]'");
		CHECK(tau::get(src).find_top(is<node_t, tau::bf_neg>) != nullptr);
		CHECK(fuse_constants<node_t>(src) == src);
		bv_widening_pass_scope pass;
		CHECK(fuse_constants<node_t>(src) == parse_bf_or_fail("{252}:bv[8]"));
	}

	TEST_CASE("1 | X and X & 1 fold only when X fits its type") {
		bv_widening_scope widen;
		CHECK(parse_bf_or_fail("1:bv[8] | x:bv[8]") == parse_bf_or_fail("1:bv[8]"));
		CHECK(parse_bf_or_fail("x:bv[8] & 1:bv[8]") == parse_bf_or_fail("x:bv[8]"));
		tref o = parse_bf_or_fail("1:bv[8] | (x:bv[8] + y:bv[8])");
		CHECK(tau::get(o).find_top(is<node_t, tau::bf_or>) != nullptr);
		tref a = parse_bf_or_fail("(x:bv[8] + y:bv[8]) & 1:bv[8]");
		CHECK(tau::get(a).find_top(is<node_t, tau::bf_and>) != nullptr);
	}
}

// ---------------------------------------------------------------------------
// Symbolic division operands: the folds must respect bvudiv(0, 0) = all ones.
// `x / x` is 1 and `0 / x` is 0 only when x != 0; for x = 0 both are the top
// element, so neither may be folded while x is symbolic. The equalities are
// decided through the full sat pipeline so a fold that pre-empts cvc5 shows
// up as a wrong answer. Formulas are parsed with wff() first: the string
// overloads of api::sat/valid go through get_spec_or_term (specification
// first, then term), and in Debug valid() on the quantified formulas below
// aborted in build_wff_neg during normalization through that path, while
// the same text through the REPL answers correctly.
// ---------------------------------------------------------------------------

TEST_SUITE("bv term_div/term_mod: symbolic operands and division by zero") {

	TEST_CASE("x / x is the top element at x = 0") {
		CHECK(tau_api::sat(wff("ex x:bv[8] (x = {0}:bv[8] && x / x = {255}:bv[8])")).value());
		CHECK(!tau_api::sat(wff("ex x:bv[8] (x = {0}:bv[8] && x / x = {1}:bv[8])")).value());
	}

	TEST_CASE("x / x is one for x != 0") {
		CHECK(tau_api::valid(wff("all x:bv[8] (x != {0}:bv[8] -> x / x = {1}:bv[8])")).value());
	}

	TEST_CASE("0 / x is the top element at x = 0") {
		CHECK(tau_api::sat(wff("ex x:bv[8] (x = {0}:bv[8] && {0}:bv[8] / x = {255}:bv[8])")).value());
		CHECK(!tau_api::sat(wff("ex x:bv[8] (x = {0}:bv[8] && {0}:bv[8] / x = {0}:bv[8])")).value());
	}

	TEST_CASE("0 / x is zero for x != 0") {
		CHECK(tau_api::valid(wff("all x:bv[8] (x != {0}:bv[8] -> {0}:bv[8] / x = {0}:bv[8])")).value());
	}

	TEST_CASE("0 / constant still folds") {
		CHECK(parse_bf_or_fail("0:bv[8] / {7}:bv[8]") == parse_bf_or_fail("0:bv[8]"));
		CHECK(parse_bf_or_fail("0:bv[8] / {0}:bv[8]") == parse_bf_or_fail("1:bv[8]"));
	}

	TEST_CASE("top element % 0 is the top element through sat") {
		CHECK(tau_api::sat(wff("{255}:bv[8] % 0 = {255}:bv[8]")).value());
		CHECK(!tau_api::sat(wff("{255}:bv[8] % 0 = {1}:bv[8]")).value());
	}
}
