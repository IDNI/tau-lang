// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Formulas over bitvectors and their right answers: every operation, every
// comparison, terms built of several of them, quantifiers of both kinds, and
// laws at the widths 8, 32 and 128.

#include <string>
#include <vector>

#include "test_answers.h"

TEST_SUITE("answers over bitvectors") {

	TEST_CASE("operations under fex and fall") {
		check_answers({
			{ "F", "ex x:bv[2] ((fex y:bv[2] (y & x)) = x + { 1 }:bv[2])" },
		});
	}

	TEST_CASE("bvadd") {
		check_answers({
			{ "T", "ex x (x = { 3 }:bv[4] && x + { 5 }:bv[4] = { 8 }:bv[4])" },
			{ "F", "ex x (x = { 3 }:bv[4] && x + { 5 }:bv[4] = { 9 }:bv[4])" },
			{ "T", "ex x (x = { 0 }:bv[4] && x + { 0 }:bv[4] = { 0 }:bv[4])" },
			{ "T", "ex x (x = { 15 }:bv[4] && x + { 1 }:bv[4] = { 0 }:bv[4])" },
			{ "T", "ex x (x = { 7 }:bv[4] && x + { 9 }:bv[4] = { 0 }:bv[4])" },
			{ "T", "ex x (x = { 6 }:bv[4] && x + { 6 }:bv[4] = { 12 }:bv[4])" },
			{ "T", "all x x:bv[4] + { 0 }:bv[4] = x:bv[4]" },
		});
	}

	TEST_CASE("bvsub") {
		check_answers({
			{ "T", "ex x (x = { 8 }:bv[4] && x - { 5 }:bv[4] = { 3 }:bv[4])" },
			{ "F", "ex x (x = { 8 }:bv[4] && x - { 5 }:bv[4] = { 4 }:bv[4])" },
			{ "T", "ex x (x = { 5 }:bv[4] && x - { 5 }:bv[4] = { 0 }:bv[4])" },
			{ "T", "ex x (x = { 0 }:bv[4] && x - { 1 }:bv[4] = { 15 }:bv[4])" },
			{ "T", "ex x (x = { 3 }:bv[4] && x - { 5 }:bv[4] = { 14 }:bv[4])" },
			{ "T", "all x x:bv[4] - x:bv[4] = { 0 }:bv[4]" },
		});
	}

	TEST_CASE("bvmul") {
		check_answers({
			{ "T", "ex x (x = { 3 }:bv[4] && x * { 4 }:bv[4] = { 12 }:bv[4])" },
			{ "F", "ex x (x = { 3 }:bv[4] && x * { 4 }:bv[4] = { 13 }:bv[4])" },
			{ "T", "ex x (x = { 7 }:bv[4] && x * { 0 }:bv[4] = { 0 }:bv[4])" },
			{ "T", "ex x (x = { 7 }:bv[4] && x * { 1 }:bv[4] = { 7 }:bv[4])" },
			{ "T", "ex x (x = { 3 }:bv[4] && x * { 6 }:bv[4] = { 2 }:bv[4])" },
			{ "T", "ex x (x = { 5 }:bv[4] && x * { 3 }:bv[4] = { 15 }:bv[4])" },
		});
	}

	TEST_CASE("single bits") {
		check_answers({
			{ "T", "ex x (x = { 5 }:bv[4] && x & { 1 }:bv[4] = { 1 }:bv[4])" },
			{ "T", "ex x (x = { 5 }:bv[4] && x & { 2 }:bv[4] = { 0 }:bv[4])" },
			{ "T", "ex x (x = { 5 }:bv[4] && x & { 4 }:bv[4] = { 4 }:bv[4])" },
			{ "T", "ex x (x = { 5 }:bv[4] && x & { 8 }:bv[4] = { 0 }:bv[4])" },
			{ "T", "ex x (x = { 6 }:bv[4] && x & { 1 }:bv[4] = { 0 }:bv[4])" },
			{ "T", "ex x (x = { 0 }:bv[4] && x & { 15 }:bv[4] = { 0 }:bv[4])" },
			{ "T", "ex x (x = { 15 }:bv[4] && x & { 15 }:bv[4] = { 15 }:bv[4])" },
		});
	}

	TEST_CASE("bvshl_by_one") {
		check_answers({
			{ "T", "ex x ex y (x = { 1 }:bv[4] && x << { 1 }:bv[4] = y && y = { 2 }:bv[4])" },
			{ "T", "ex x ex y (x = { 4 }:bv[4] && x << { 1 }:bv[4] = y && y = { 8 }:bv[4])" },
			{ "T", "ex x ex y (x = { 8 }:bv[4] && x << { 1 }:bv[4] = y && y = { 0 }:bv[4])" },
			{ "T", "ex x ex y (x = { 6 }:bv[4] && x << { 1 }:bv[4] = y "
				"&& y = { 12 }:bv[4])" },
		});
	}

	TEST_CASE("bvshl") {
		check_answers({
			{ "T", "ex x ex y (x = { 3 }:bv[4] && x << { 2 }:bv[4] = y "
				"&& y = { 12 }:bv[4])" },
			{ "T", "ex x ex y (x = { 1 }:bv[4] && x << { 4 }:bv[4] = y && y = { 0 }:bv[4])" },
		});
	}

	TEST_CASE("bvshr_by_one") {
		check_answers({
			{ "T", "ex x ex y (x = { 4 }:bv[4] && x >> { 1 }:bv[4] = y && y = { 2 }:bv[4])" },
			{ "T", "ex x ex y (x = { 8 }:bv[4] && x >> { 1 }:bv[4] = y && y = { 4 }:bv[4])" },
			{ "T", "ex x ex y (x = { 1 }:bv[4] && x >> { 1 }:bv[4] = y && y = { 0 }:bv[4])" },
			{ "T", "ex x ex y (x = { 6 }:bv[4] && x >> { 1 }:bv[4] = y && y = { 3 }:bv[4])" },
		});
	}

	TEST_CASE("bvshr") {
		check_answers({
			{ "F", "ex x ex y (x = { 6 }:bv[4] && x >> { 1 }:bv[4] = y && y = { 6 }:bv[4])" },
			{ "T", "ex x ex y (x = { 15 }:bv[4] && x >> { 4 }:bv[4] = y "
				"&& y = { 0 }:bv[4])" },
		});
	}

	TEST_CASE("bvlt") {
		check_answers({
			{ "T", "ex x (x = { 0 }:bv[4] && x < { 1 }:bv[4])" },
			{ "T", "ex x (x = { 2 }:bv[4] && x < { 3 }:bv[4])" },
			{ "T", "ex x (x = { 4 }:bv[4] && x < { 5 }:bv[4])" },
			{ "T", "ex x (x = { 2 }:bv[2] && x < { 3 }:bv[2])" },
		});
	}

	TEST_CASE("bvgt") {
		check_answers({
			{ "T", "ex x (x = { 8 }:bv[4] && x > { 0 }:bv[4])" },
			{ "T", "ex x (x = { 1 }:bv[4] && x > { 0 }:bv[4])" },
			{ "F", "ex x x:bv[4] > x:bv[4]" },
			{ "F", "ex x (x = { 0 }:bv[4] && x > { 0 }:bv[4])" },
			{ "F", "ex x (x = { 2 }:bv[2] && x > { 3 }:bv[2])" },
			{ "T", "ex x (x = { 3 }:bv[2] && x > { 2 }:bv[2])" },
			{ "T", "ex x ex y (x = { 9223372036854775808 }:bv[64] "
				"&& x >> { 63 }:bv[64] = y && y = { 1 }:bv[64])" },
		});
	}

	TEST_CASE("bvgteq") {
		check_answers({
			{ "F", "ex x (x = { 2 }:bv[2] && x >= { 3 }:bv[2])" },
			{ "T", "ex x (x = { 1 }:bv[4] && x >= { 0 }:bv[4])" },
		});
	}

	TEST_CASE("bvlteq") {
		check_answers({
			{ "T", "all x x:bv[4] <= x:bv[4]" },
			{ "T", "ex x (x = { 2 }:bv[2] && x <= { 3 }:bv[2])" },
			{ "F", "ex x (x = { 3 }:bv[2] && x <= { 2 }:bv[2])" },
			{ "T", "ex x (x = { 0 }:bv[4] && x <= { 1 }:bv[4])" },
		});
	}

	TEST_CASE("bvnlteq") {
		check_answers({
			{ "T", "ex x (x = { 1 }:bv[4] && x !<= { 0 }:bv[4])" },
		});
	}

	TEST_CASE("bvdiv") {
		check_answers({
			{ "T", "ex x ex y (x = { 10 }:bv[4] && x / { 3 }:bv[4] = y && y = { 3 }:bv[4])" },
			{ "F", "ex x ex y (x = { 10 }:bv[4] && x / { 3 }:bv[4] = y && y = { 2 }:bv[4])" },
			{ "T", "ex x ex y (x = { 9 }:bv[4] && x / { 3 }:bv[4] = y && y = { 3 }:bv[4])" },
			{ "T", "ex x ex y (x = { 0 }:bv[4] && x / { 5 }:bv[4] = y && y = { 0 }:bv[4])" },
			{ "T", "ex x ex y (x = { 7 }:bv[4] && x / { 4 }:bv[4] = y && y = { 1 }:bv[4])" },
			{ "T", "ex x ex y (x = { 1 }:bv[4] && x / { 1 }:bv[4] = y && y = { 1 }:bv[4])" },
			{ "T", "all x:bv[4] x / { 0 }:bv[4] = { 15 }:bv[4]" },
		});
	}

	TEST_CASE("bvmod") {
		check_answers({
			{ "T", "ex x ex y (x = { 10 }:bv[4] && x % { 3 }:bv[4] = y && y = { 1 }:bv[4])" },
			{ "F", "ex x ex y (x = { 10 }:bv[4] && x % { 3 }:bv[4] = y && y = { 2 }:bv[4])" },
			{ "T", "ex x ex y (x = { 9 }:bv[4] && x % { 3 }:bv[4] = y && y = { 0 }:bv[4])" },
			{ "T", "ex x ex y (x = { 7 }:bv[4] && x % { 4 }:bv[4] = y && y = { 3 }:bv[4])" },
			{ "T", "all x x:bv[4] % { 4 }:bv[4] < { 4 }:bv[4]" },
			{ "T", "ex x ex y (x = { 0 }:bv[4] && x % { 3 }:bv[4] = y && y = { 0 }:bv[4])" },
		});
	}

	TEST_CASE("equality") {
		check_answers({
			{ "T", "ex x ex q ex r (x = { 10 }:bv[4] && x / { 3 }:bv[4] = q "
				"&& x % { 3 }:bv[4] = r && q = { 3 }:bv[4] && r = { 1 }:bv[4])" },
			{ "T", "ex x ex q ex r (x = { 9 }:bv[4] && x / { 3 }:bv[4] = q "
				"&& x % { 3 }:bv[4] = r && q = { 3 }:bv[4] && r = { 0 }:bv[4])" },
			{ "T", "ex x ex q ex r (x = { 7 }:bv[4] && x / { 4 }:bv[4] = q "
				"&& x % { 4 }:bv[4] = r && q = { 1 }:bv[4] && r = { 3 }:bv[4])" },
			{ "F", "ex x ex q ex r (x = { 10 }:bv[4] && x / { 3 }:bv[4] = q "
				"&& x % { 3 }:bv[4] = r && r = { 2 }:bv[4])" },
		});
	}

	TEST_CASE("bvmin") {
		check_answers({
			{ "T", "ex x (x = { 3 }:bv[4] && min(x, { 5 }:bv[4]) = { 3 }:bv[4])" },
			{ "F", "ex x (x = { 3 }:bv[4] && min(x, { 5 }:bv[4]) = { 5 }:bv[4])" },
			{ "T", "ex x (x = { 5 }:bv[4] && min(x, { 3 }:bv[4]) = { 3 }:bv[4])" },
			{ "T", "ex x ex y (x = { 7 }:bv[4] && y = { 7 }:bv[4] "
				"&& min(x, y) = { 7 }:bv[4])" },
			{ "T", "ex x (x = { 12 }:bv[4] && min(x, { 3 }:bv[4]) = { 3 }:bv[4])" },
			{ "F", "ex x (x = { 12 }:bv[4] && min(x, { 3 }:bv[4]) = { 12 }:bv[4])" },
			{ "T", "ex x ex y (x = { 9 }:bv[4] && y = { 2 }:bv[4] "
				"&& min(x, y) = { 2 }:bv[4])" },
			{ "F", "ex x ex y (x = { 9 }:bv[4] && y = { 2 }:bv[4] "
				"&& min(x, y) = { 9 }:bv[4])" },
		});
	}

	TEST_CASE("bvmax") {
		check_answers({
			{ "T", "ex x (x = { 3 }:bv[4] && max(x, { 5 }:bv[4]) = { 5 }:bv[4])" },
			{ "F", "ex x (x = { 3 }:bv[4] && max(x, { 5 }:bv[4]) = { 3 }:bv[4])" },
			{ "T", "ex x (x = { 5 }:bv[4] && max(x, { 3 }:bv[4]) = { 5 }:bv[4])" },
			{ "T", "ex x ex y (x = { 7 }:bv[4] && y = { 7 }:bv[4] "
				"&& max(x, y) = { 7 }:bv[4])" },
			{ "T", "ex x (x = { 12 }:bv[4] && max(x, { 3 }:bv[4]) = { 12 }:bv[4])" },
			{ "F", "ex x (x = { 12 }:bv[4] && max(x, { 3 }:bv[4]) = { 3 }:bv[4])" },
			{ "T", "ex x ex y (x = { 9 }:bv[4] && y = { 2 }:bv[4] "
				"&& max(x, y) = { 9 }:bv[4])" },
			{ "F", "ex x ex y (x = { 9 }:bv[4] && y = { 2 }:bv[4] "
				"&& max(x, y) = { 2 }:bv[4])" },
		});
	}

	TEST_CASE("bvmin/bvmax composition") {
		check_answers({
			{ "T", "ex a ex b (a = { 5 }:bv[4] && b = { 2 }:bv[4] "
				"&& max(min(a, b), { 3 }:bv[4]) = { 3 }:bv[4])" },
			{ "T", "ex a ex b (a = { 5 }:bv[4] && b = { 2 }:bv[4] "
				"&& min(a + b, a - b) = { 3 }:bv[4])" },
			{ "T", "ex x ex y (x = { 13 }:bv[4] && y = { 5 }:bv[4] "
				"&& x + min(y, x') = { 15 }:bv[4])" },
		});
	}

	TEST_CASE("bvneq") {
		check_answers({
			{ "F", "ex x x:bv[4] != x:bv[4]" },
			{ "F", "ex x ex y (x = { 0 }:bv[4] && y = { 0 }:bv[4] && x != y)" },
			{ "T", "ex x ex y (x = { 0 }:bv[4] && y = { 1 }:bv[4] && x != y)" },
			{ "F", "ex x ex y (x = { 5 }:bv[4] && y = { 5 }:bv[4] && x != y)" },
			{ "T", "ex x ex y (x = { 5 }:bv[4] && y = { 3 }:bv[4] && x != y)" },
			{ "T", "ex x ex y (x = { 8 }:bv[4] && y = { 0 }:bv[4] && x != y)" },
			{ "T", "ex x ex y (x = { 15 }:bv[4] && y = { 0 }:bv[4] && x != y)" },
			{ "F", "ex x ex y (x = { 7 }:bv[4] && y = { 7 }:bv[4] && x != y)" },
			{ "T", "ex x ex y (x = { 6 }:bv[4] && y = { 7 }:bv[4] && x != y)" },
			{ "T", "ex x ex y x:bv[4] != y:bv[4]" },
			{ "F", "all x x:bv[4] != x:bv[4]" },
		});
	}

	TEST_CASE("bvlt bugs") {
		check_answers({
			{ "F", "ex x x:bv[4] < x:bv[4]" },
			{ "F", "ex x (x = { 1 }:bv[4] && x < { 0 }:bv[4])" },
			{ "F", "ex x (x = { 3 }:bv[2] && x < { 2 }:bv[2])" },
			{ "F", "ex x (x = { 0 }:bv[4] && x < { 0 }:bv[4])" },
			{ "T", "ex x (x = { 0 }:bv[4] && x < { 8 }:bv[4])" },
		});
	}

	TEST_CASE("bvgteq bugs") {
		check_answers({
			{ "T", "all x x:bv[4] >= x:bv[4]" },
			{ "T", "ex x (x = { 3 }:bv[2] && x >= { 2 }:bv[2])" },
		});
	}

	TEST_CASE("bvnlteq bugs") {
		check_answers({
			{ "T", "ex x (x = { 3 }:bv[2] && x !<= { 1 }:bv[2])" },
			{ "F", "ex x x:bv[4] !<= x:bv[4]" },
		});
	}

	TEST_CASE("bvshr bugs") {
		check_answers({
			{ "T", "ex x ex y (x = { 8 }:bv[4] && x >> { 2 }:bv[4] = y && y = { 2 }:bv[4])" },
		});
	}

	TEST_CASE("bvshl bugs") {
		check_answers({
			{ "T", "ex x ex y (x = { 3 }:bv[4] && x << { 3 }:bv[4] = y && y = { 8 }:bv[4])" },
			{ "F", "ex x ex y (x = { 1 }:bv[4] && x << { 1 }:bv[4] = y && y = { 3 }:bv[4])" },
		});
	}

	TEST_CASE("bvcast") {
		check_answers({
			{ "T", "(bv[4]) { 2 }:bv[2] = { 2 }:bv[4]" },
			{ "T", "ex x (x = { 2 }:bv[2] && (bv[4]) x = { 2 }:bv[4])" },
			{ "T", "ex x (x = { 3 }:bv[2] && (bv[4]) x = { 3 }:bv[4])" },
			{ "T", "ex x (x = { 0 }:bv[2] && (bv[4]) x = { 0 }:bv[4])" },
			{ "F", "ex x (x = { 3 }:bv[2] && (bv[4]) x = { 11 }:bv[4])" },
			{ "F", "ex x (x = { 2 }:bv[2] && (bv[4]) x = { 3 }:bv[4])" },
			{ "T", "ex x (x = { 7 }:bv[4] && (bv[2]) x = { 3 }:bv[2])" },
			{ "T", "ex x (x = { 14 }:bv[4] && (bv[2]) x = { 2 }:bv[2])" },
			{ "T", "ex x (x = { 4 }:bv[4] && (bv[2]) x = { 0 }:bv[2])" },
			{ "F", "ex x (x = { 7 }:bv[4] && (bv[2]) x = { 0 }:bv[2])" },
			{ "T", "ex x (x = { 5 }:bv[4] && (bv[4]) x = { 5 }:bv[4])" },
			{ "F", "ex x (x = { 5 }:bv[4] && (bv[4]) x = { 6 }:bv[4])" },
			{ "T", "ex x (x = { 1 }:bv[1] && (bv[64]) x = { 1 }:bv[64])" },
			{ "T", "ex x (x = { 9223372036854775808 }:bv[64] && (bv[1]) x = { 0 }:bv[1])" },
			{ "T", "ex x (x = { 3 }:bv[4] && (bv[8]) x = { 3 }:bv[8])" },
		});
	}

	TEST_CASE("bvnlt") {
		check_answers({
			{ "T", "ex x (x = { 3 }:bv[2] && x !< { 2 }:bv[2])" },
			{ "F", "ex x (x = { 1 }:bv[4] && x !< { 2 }:bv[4])" },
			{ "T", "ex x (x = { 2 }:bv[4] && x !< { 2 }:bv[4])" },
			{ "T", "ex x (x = { 0 }:bv[4] && x !< { 0 }:bv[4])" },
			{ "F", "ex x (x = { 0 }:bv[4] && x !< { 1 }:bv[4])" },
		});
	}

	TEST_CASE("bvngt") {
		check_answers({
			{ "F", "ex x (x = { 3 }:bv[2] && x !> { 2 }:bv[2])" },
			{ "T", "ex x (x = { 1 }:bv[4] && x !> { 2 }:bv[4])" },
			{ "T", "ex x (x = { 2 }:bv[4] && x !> { 2 }:bv[4])" },
			{ "T", "ex x (x = { 0 }:bv[4] && x !> { 0 }:bv[4])" },
			{ "T", "ex x (x = { 0 }:bv[4] && x !> { 1 }:bv[4])" },
		});
	}

	TEST_CASE("bvngteq") {
		check_answers({
			{ "F", "ex x (x = { 3 }:bv[2] && x !>= { 1 }:bv[2])" },
			{ "F", "ex x x:bv[4] !>= x:bv[4]" },
			{ "F", "ex x (x = { 1 }:bv[4] && x !>= { 0 }:bv[4])" },
			{ "T", "ex x (x = { 0 }:bv[4] && x !>= { 1 }:bv[4])" },
		});
	}

	TEST_CASE("atoms beside others in a formula") {
		check_answers({
			{ "T", "ex x (x = { 12 }:bv[4] && x !< { 1 }:bv[4]' - { 3 }:bv[4])" },
			{ "F", "ex x (x = { 2 }:bv[4] && x !< { 1 }:bv[4]' - { 3 }:bv[4])" },
			{ "T", "ex x (x = { 12 }:bv[4] && x > { 1 }:bv[4]' - { 3 }:bv[4])" },
		});
	}

	TEST_CASE("greater than, at the lowest bit") {
		check_answers({
			{ "T", "ex x (x = { 2 }:bv[2] && x > { 1 }:bv[2])" },
			{ "T", "ex x (x = { 4 }:bv[4] && x > { 3 }:bv[4])" },
			{ "T", "ex x (x = { 3 }:bv[4] && x > { 2 }:bv[4])" },
			{ "F", "ex x (x = { 1 }:bv[4] && x > { 2 }:bv[4])" },
		});
	}

	TEST_CASE("intervals") {
		check_answers({
			{ "T", "ex x (x = { 3 }:bv[4] && { 2 }:bv[4] <= x <= { 5 }:bv[4])" },
			{ "F", "ex x (x = { 1 }:bv[4] && { 2 }:bv[4] <= x <= { 5 }:bv[4])" },
			{ "F", "ex x (x = { 9 }:bv[4] && { 2 }:bv[4] <= x <= { 5 }:bv[4])" },
			{ "T", "ex x (x = { 5 }:bv[4] && { 2 }:bv[4] <= x <= { 5 }:bv[4])" },
			{ "T", "all x:bv[4] (({ 0 }:bv[4] <= x <= { 1 }:bv[4]) <-> (x = { 0 }:bv[4] "
				"|| x = { 1 }:bv[4]))" },
		});
	}

	TEST_CASE("more complex formulas") {
		check_answers({
			{ "T", "all x:bv[4] all y:bv[4] ex z:bv[4] (x + y = z)" },
			{ "F", "all x:bv[4] all y:bv[4] all z:bv[4] (x + y = z)" },
			{ "T", "ex x:bv[4] (x * { 3 }:bv[4] = { 1 }:bv[4])" },
			{ "F", "all x:bv[4] (x * { 3 }:bv[4] = { 1 }:bv[4])" },
			{ "T", "all x:bv[4] (x << { 1 }:bv[4] != { 1 }:bv[4])" },
			{ "F", "ex x:bv[4] (x << { 1 }:bv[4] = { 1 }:bv[4])" },
		});
	}

	TEST_CASE("nested arithmetic operands") {
		check_answers({
			{ "T", "ex a ex b ex c (a = { 1 }:bv[4] && b = { 2 }:bv[4] && c = { 3 }:bv[4] "
				"&& (a + b) + c = { 6 }:bv[4])" },
			{ "F", "ex a ex b ex c (a = { 1 }:bv[4] && b = { 2 }:bv[4] && c = { 3 }:bv[4] "
				"&& (a + b) + c = { 7 }:bv[4])" },
			{ "T", "ex a ex b (a = { 3 }:bv[4] && b = { 8 }:bv[4] "
				"&& a + (b >> { 1 }:bv[4]) = { 7 }:bv[4])" },
			{ "F", "ex a ex b (a = { 3 }:bv[4] && b = { 8 }:bv[4] "
				"&& a + (b >> { 1 }:bv[4]) = { 8 }:bv[4])" },
			{ "T", "ex a ex b (a = { 5 }:bv[4] && b = { 2 }:bv[4] "
				"&& (a - b) << { 2 }:bv[4] = { 12 }:bv[4])" },
			{ "F", "ex a ex b (a = { 5 }:bv[4] && b = { 2 }:bv[4] "
				"&& (a - b) << { 2 }:bv[4] = { 13 }:bv[4])" },
			{ "T", "ex a ex b ex c (a = { 5 }:bv[4] && b = { 2 }:bv[4] "
				"&& ((a - b) >> { 3 }:bv[4]) + ((a - b) << { 4 }:bv[4]) = c "
				"&& c = { 0 }:bv[4])" },
			{ "F", "ex a ex b ex c (a = { 5 }:bv[4] && b = { 2 }:bv[4] "
				"&& ((a - b) >> { 3 }:bv[4]) + ((a - b) << { 4 }:bv[4]) = c "
				"&& c = { 1 }:bv[4])" },
		});
	}

	TEST_CASE("arithmetic beside other atoms") {
		check_answers({
			{ "T", "ex a ex b (a = { 2 }:bv[4] && b = { 3 }:bv[4] "
				"&& (a + b) + { 1 }:bv[4] = { 6 }:bv[4])" },
			{ "F", "ex a ex b (a = { 2 }:bv[4] && b = { 3 }:bv[4] "
				"&& (a + b) + { 1 }:bv[4] = { 7 }:bv[4])" },
			{ "T", "ex a ex b (a = { 2 }:bv[4] && b = { 3 }:bv[4] "
				"&& (a + b) + { 1 }:bv[4] != { 7 }:bv[4])" },
			{ "F", "ex a ex b (a = { 2 }:bv[4] && b = { 3 }:bv[4] "
				"&& (a + b) + { 1 }:bv[4] != { 6 }:bv[4])" },
			{ "T", "ex a ex b (a = { 20 }:bv[8] && b = { 30 }:bv[8] "
				"&& (a + b) + { 5 }:bv[8] = { 55 }:bv[8])" },
			{ "F", "ex a ex b (a = { 20 }:bv[8] && b = { 30 }:bv[8] "
				"&& (a + b) + { 5 }:bv[8] = { 56 }:bv[8])" },
			{ "T", "ex a ex b (a = { 20 }:bv[8] && b = { 30 }:bv[8] "
				"&& (a + b) + { 5 }:bv[8] != { 56 }:bv[8])" },
			{ "F", "ex a ex b (a = { 20 }:bv[8] && b = { 30 }:bv[8] "
				"&& (a + b) + { 5 }:bv[8] != { 55 }:bv[8])" },
			{ "T", "ex a ex b (a = { 2 }:bv[4] && b = { 3 }:bv[4] && a + b >= { 5 }:bv[4])" },
			{ "F", "ex a ex b (a = { 2 }:bv[4] && b = { 3 }:bv[4] && a + b >= { 6 }:bv[4])" },
			{ "T", "ex a ex b (a = { 2 }:bv[4] && b = { 3 }:bv[4] && a + b < { 6 }:bv[4])" },
			{ "F", "ex a ex b (a = { 2 }:bv[4] && b = { 3 }:bv[4] && a + b < { 5 }:bv[4])" },
			{ "T", "ex a ex b (a = { 2 }:bv[4] && b = { 3 }:bv[4] "
				"&& a + b !<= { 4 }:bv[4])" },
			{ "F", "ex a ex b (a = { 2 }:bv[4] && b = { 3 }:bv[4] "
				"&& a + b !<= { 5 }:bv[4])" },
			{ "T", "ex a ex b (a = { 20 }:bv[8] && b = { 30 }:bv[8] "
				"&& a + b >= { 50 }:bv[8])" },
			{ "F", "ex a ex b (a = { 20 }:bv[8] && b = { 30 }:bv[8] "
				"&& a + b >= { 51 }:bv[8])" },
			{ "T", "ex a ex b (a = { 20 }:bv[8] && b = { 30 }:bv[8] "
				"&& a + b < { 51 }:bv[8])" },
			{ "F", "ex a ex b (a = { 20 }:bv[8] && b = { 30 }:bv[8] "
				"&& a + b < { 50 }:bv[8])" },
			{ "T", "ex a ex b (a = { 20 }:bv[8] && b = { 30 }:bv[8] "
				"&& a + b !<= { 49 }:bv[8])" },
			{ "F", "ex a ex b (a = { 20 }:bv[8] && b = { 30 }:bv[8] "
				"&& a + b !<= { 50 }:bv[8])" },
			{ "T", "ex a ex b ex c ex d (a = { 1 }:bv[4] && b = { 2 }:bv[4] "
				"&& c = { 1 }:bv[4] && d = { 1 }:bv[4] && a + b >= c + d)" },
			{ "F", "ex a ex b ex c ex d (a = { 1 }:bv[4] && b = { 2 }:bv[4] "
				"&& c = { 3 }:bv[4] && d = { 2 }:bv[4] && a + b >= c + d)" },
			{ "T", "ex a ex b (a = { 1000 }:bv[16] && b = { 2000 }:bv[16] "
				"&& a + b = { 3000 }:bv[16])" },
			{ "T", "ex a ex b (a = { 1000 }:bv[16] && b = { 2000 }:bv[16] "
				"&& a + b >= { 3000 }:bv[16])" },
			{ "T", "ex a ex b (a = { 100000 }:bv[32] && b = { 200000 }:bv[32] "
				"&& a + b = { 300000 }:bv[32])" },
			{ "T", "ex a ex b (a = { 1000000000 }:bv[64] && b = { 2000000000 }:bv[64] "
				"&& a + b = { 3000000000 }:bv[64])" },
			{ "T", "ex a ex b ex c (a = { 500 }:bv[16] && b = { 200 }:bv[16] "
				"&& ((a - b) >> { 3 }:bv[16]) + ((a - b) << { 4 }:bv[16]) = c)" },
			{ "T", "ex a ex b ex c (a = { 500000 }:bv[64] && b = { 200000 }:bv[64] "
				"&& ((a - b) >> { 3 }:bv[64]) + ((a - b) << { 4 }:bv[64]) = c)" },
			{ "T", "ex a ex b (a = { 1000000000 }:bv[64] && b = { 2000000000 }:bv[64] "
				"&& a + b >= { 2999999999 }:bv[64])" },
			{ "T", "ex x (x = { 1 }:bv[2] && x + { 1 }:bv[2] != { 3 }:bv[2])" },
			{ "F", "ex x (x = { 2 }:bv[2] && x + { 1 }:bv[2] != { 3 }:bv[2])" },
			{ "T", "ex x (x + { 1 }:bv[2] = { 2 }:bv[2] && x != { 0 }:bv[2])" },
			{ "F", "ex x (x + { 1 }:bv[2] = { 2 }:bv[2] && x != { 1 }:bv[2])" },
			{ "T", "ex x (x + { 1 }:bv[4] = { 5 }:bv[4] && x != { 0 }:bv[4])" },
			{ "F", "ex x (x + { 1 }:bv[4] = { 5 }:bv[4] && x != { 4 }:bv[4])" },
			{ "T", "ex x (x = { 0 }:bv[2] && x + { 1 }:bv[2] != { 3 }:bv[2] "
				"&& x + { 1 }:bv[2] >= { 1 }:bv[2])" },
			{ "F", "ex x (x = { 2 }:bv[2] && x + { 1 }:bv[2] != { 3 }:bv[2] "
				"&& x + { 1 }:bv[2] >= { 1 }:bv[2])" },
			{ "T", "ex a ex b ex c (a:bv[2] + b:bv[2] != c:bv[2])" },
			{ "F", "ex x (x != { 0 }:bv[2] && x != { 1 }:bv[2] && x != { 2 }:bv[2] "
				"&& x != { 3 }:bv[2])" },
		});
	}

	TEST_CASE("bvcast nested") {
		check_answers({
			{ "T", "(bv[8]) (bv[4]) { 2 }:bv[2] = { 2 }:bv[8]" },
			{ "T", "ex x (x = { 2 }:bv[2] && (bv[8]) (bv[4]) x = { 2 }:bv[8])" },
			{ "T", "ex x (x = { 3 }:bv[2] && (bv[8]) ((bv[4]) x) = { 3 }:bv[8])" },
			{ "T", "ex x (x = { 7 }:bv[4] && (bv[8]) (bv[2]) x = { 3 }:bv[8])" },
			{ "F", "ex x (x = { 7 }:bv[4] && (bv[8]) (bv[2]) x = { 7 }:bv[8])" },
			{ "T", "ex x (x = { 5 }:bv[4] && (bv[4]) (bv[4]) x = { 5 }:bv[4])" },
			{ "T", "ex x ex y (x = { 3 }:bv[2] && (bv[4]) x = y "
				"&& y + { 1 }:bv[4] = { 4 }:bv[4])" },
		});
	}

	TEST_CASE("chained arithmetic in a single atom") {
		check_answers({
			{ "T", "ex x:bv[4] ex y:bv[4] ex z:bv[4] (x + y + z = { 7 }:bv[4])" },
			{ "F", "all x:bv[4] all y:bv[4] all z:bv[4] (x + y + z = { 7 }:bv[4])" },
			{ "T", "ex x:bv[4] (x + x + { 2 }:bv[4] = { 8 }:bv[4])" },
			{ "F", "ex x:bv[4] (x + x + { 2 }:bv[4] = { 7 }:bv[4])" },
			{ "T", "ex x:bv[4] (x - { 1 }:bv[4] - { 2 }:bv[4] = { 5 }:bv[4])" },
			{ "T", "ex x:bv[4] ((x + { 1 }:bv[4]) * { 2 }:bv[4] = { 6 }:bv[4])" },
			{ "T", "ex x:bv[4] ((x + { 1 }:bv[4]) << { 1 }:bv[4] = { 6 }:bv[4])" },
			{ "T", "ex x:bv[4] ((x + { 1 }:bv[4]) / { 2 }:bv[4] = { 2 }:bv[4])" },
			{ "T", "ex x:bv[4] ((x + { 1 }:bv[4]) % { 3 }:bv[4] = { 1 }:bv[4])" },
		});
	}

	TEST_CASE("arithmetic under a cast") {
		check_answers({
			{ "T", "ex x:bv[8] ((bv[4]) (x + { 1 }:bv[8]) = { 2 }:bv[4])" },
			{ "F", "all x:bv[8] ((bv[4]) (x + { 1 }:bv[8]) = { 2 }:bv[4])" },
			{ "T", "ex x:bv[4] ((bv[8]) (x + { 1 }:bv[4]) = { 2 }:bv[8])" },
			{ "F", "ex x:bv[4] ((bv[8]) (x + { 1 }:bv[4]) = { 200 }:bv[8])" },
		});
	}

	TEST_CASE("bvmul and bvdiv: constants that take the longer paths") {
		check_answers({
			{ "T", "ex x (x = { 3 }:bv[4] && x * { 7 }:bv[4] = { 5 }:bv[4])" },
			{ "F", "ex x (x = { 3 }:bv[4] && x * { 7 }:bv[4] = { 6 }:bv[4])" },
			{ "T", "ex x (x = { 10 }:bv[128] && x / { 3 }:bv[128] = { 3 }:bv[128])" },
		});
	}

#if defined(TAU_PACK_HAS_BA_QLT) && defined(TAU_PACK_HAS_BA_SBF)
	TEST_CASE("beside atoms of another algebra") {
		check_answers({
			{ "T", "all a:qlt, b:qlt ((ex x (a < b && x:bv[4] + { 1 }:bv[4] "
				"= { 2 }:bv[4])) <-> a < b)" },
			{ "T", "all a:qlt, b:qlt ((ex x (a > b && x:bv[4] + { 1 }:bv[4] "
				"= { 2 }:bv[4])) <-> a > b)" },
			{ "T", "all a:qlt, b:qlt ((ex x (a <= b && x:bv[4] + { 1 }:bv[4] "
				"= { 2 }:bv[4])) <-> a <= b)" },
			{ "T", "all a:qlt, b:qlt ((ex x (a >= b && x:bv[4] + { 1 }:bv[4] "
				"= { 2 }:bv[4])) <-> a >= b)" },
			{ "T", "all a:qlt, b:qlt ((ex x (a !< b && x:bv[4] + { 1 }:bv[4] "
				"= { 2 }:bv[4])) <-> a !< b)" },
			{ "T", "all a:qlt, b:qlt ((ex x (a !> b && x:bv[4] + { 1 }:bv[4] "
				"= { 2 }:bv[4])) <-> a !> b)" },
			{ "T", "all a:qlt, b:qlt ((ex x (a !<= b && x:bv[4] + { 1 }:bv[4] "
				"= { 2 }:bv[4])) <-> a !<= b)" },
			{ "T", "all a:qlt, b:qlt ((ex x (a !>= b && x:bv[4] + { 1 }:bv[4] "
				"= { 2 }:bv[4])) <-> a !>= b)" },
			{ "T", "all a:qlt ((ex x ({ 0 }:qlt <= a <= { 1 }:qlt "
				"&& x:bv[4] + { 1 }:bv[4] = { 2 }:bv[4])) "
				"<-> { 0 }:qlt <= a <= { 1 }:qlt)" },
			{ "T", "all a:sbf, b:sbf ((ex x (a = b && x:bv[4] + { 1 }:bv[4] "
				"= { 2 }:bv[4])) <-> a = b)" },
			{ "T", "all a:sbf, b:sbf ((ex x (a != b && x:bv[4] + { 1 }:bv[4] "
				"= { 2 }:bv[4])) <-> a != b)" },
		});
	}
#endif

	TEST_CASE("shifts by the width or more") {
		check_answers({
			{ "T", "all x:bv[4] x << { 4 }:bv[4] = { 0 }:bv[4]" },
			{ "T", "all x:bv[4] x >> { 9 }:bv[4] = { 0 }:bv[4]" },
			{ "T", "all x:bv[128] x << { 18446744073709551616 }:bv[128] = { 0 }:bv[128]" },
			{ "T", "all x:bv[128] x >> { 340282366920938463463374607431768211455 "
				"}:bv[128] = { 0 }:bv[128]" },
			{ "F", "all x:bv[128] x << { 3 }:bv[128] = { 0 }:bv[128]" },
		});
	}

	TEST_CASE("a variable that an equation gives") {
		check_answers({
			{ "T", "all y:bv[8] (ex x (x:bv[8] + { 1 }:bv[8] = y:bv[8]))" },
			{ "T", "all y:bv[8] (ex x (x:bv[8] - y:bv[8] = { 3 }:bv[8]))" },
			{ "T", "all y:bv[8] (ex x ({ 3 }:bv[8] - x:bv[8] = y:bv[8]))" },
			{ "T", "all y:bv[8], z:bv[8] (ex x (x:bv[8] + { 1 }:bv[8] = y:bv[8] "
				"|| z:bv[8] = { 0 }:bv[8]))" },
			{ "T", "all y:bv[8], z:bv[8] ((ex x (x:bv[8] + { 1 }:bv[8] = y:bv[8] "
				"&& z:bv[8] = { 0 }:bv[8])) <-> (z:bv[8] = { 0 }:bv[8]))" },
			{ "F", "ex x all y (x:bv[8] + y:bv[8] = { 1 }:bv[8])" },
			{ "T", "all c:bv[4], d:bv[4] (ex a (c:bv[4] + a:bv[4] = d:bv[4]))" },
			{ "T", "all c:bv[4], d:bv[4] (ex a (a:bv[4] - c:bv[4] = d:bv[4]))" },
			{ "T", "all c:bv[4], d:bv[4] (ex a (c:bv[4] - a:bv[4] = d:bv[4]))" },
			{ "T", "all c:bv[4], d:bv[4], e:bv[4] (ex a ((a:bv[4] + c:bv[4])' ^ e:bv[4] "
				"= d:bv[4]))" },
			{ "T", "all c:bv[4], d:bv[4], e:bv[4] (ex a, b, f (a:bv[4] = c:bv[4] "
				"&& b:bv[4] ^ c:bv[4] = d:bv[4] && f:bv[4] - c:bv[4] "
				"= e:bv[4]))" },
			{ "T", "all c:bv[4], d:bv[4], f:bv[4] ((ex a, b, e (a:bv[4] = c:bv[4] "
				"+ f:bv[4] && b:bv[4] & c:bv[4] = { 0 }:bv[4] "
				"&& e:bv[4] ^ c:bv[4] = { 0 }:bv[4] && d:bv[4] = { 0 }:bv[4])) "
				"<-> (d:bv[4] = { 0 }:bv[4]))" },
			{ "T", "all y:bv[4], z:bv[4] ((ex x (x:bv[4] + { 1 }:bv[4] = y:bv[4] "
				"&& z:bv[4] != x:bv[4])) "
				"<-> (z:bv[4] != y:bv[4] - { 1 }:bv[4]))" },
			{ "T", "all y:bv[2] ((ex x (x:bv[2] | y:bv[2] = { 0 }:bv[2])) "
				"<-> (y:bv[2] = { 0 }:bv[2]))" },
			{ "T", "ex y:bv[3] { 0 }:bv[3] = y:bv[3] - { 2 }:bv[3]" },
			{ "T", "all z:bv[3] ((ex y (y:bv[3] & (z:bv[3] - { 2 }:bv[3]) = { 1 }:bv[3])) "
				"<-> ((z:bv[3] - { 2 }:bv[3]) & { 1 }:bv[3] = { 1 }:bv[3]))" },
			{ "T", "ex x:bv[8] x + x = { 2 }:bv[8]" },
			{ "F", "ex x:bv[8] x + x = { 1 }:bv[8]" },
			{ "T", "ex x:bv[8] x = { 1 }:bv[8]" },
			{ "T", "all y:bv[8] ((ex x:bv[8] x + x = y) <-> (y & { 1 }:bv[8] "
				"= { 0 }:bv[8]))" },
			{ "T", "ex x ex y (x:bv[4] + { 1 }:bv[4] = y:bv[4] && x != y)" },
			{ "T", "all w:tau ex y:bv[8] ex z:tau (y + y = { 2 }:bv[8] && z&w = 0)" },
			{ "T", "all x:bv[8] ex a (a = 0 || x = 0)" },
			{ "T", "ex a ex x:bv[8] (a = 0 && x = 0)" },
		});
	}

	// Constants cut the values of a variable into cells; a test of one of them, an
	// order, a second variable of the same or of the other kind, and tests that
	// cover every value.
	TEST_CASE("a variable compared with constants") {
		check_answers({
			{ "T", "all a, b ((ex x:bv[8] ((x = { 1 }:bv[8] && a = 0) "
				"|| (x != { 1 }:bv[8] && b = 0))) <-> (a = 0 || b = 0))" },
			{ "T", "all a ((all x:bv[8] (x = { 1 }:bv[8] || a = 0)) <-> (a = 0))" },
			{ "T", "all a, b, c ((ex x:bv[8] ((x = { 1 }:bv[8] || a = 0) "
				"&& (x = { 2 }:bv[8] || b = 0) && (x != { 1 }:bv[8] "
				"|| c = 0))) <-> (a = 0 || b = 0 && c = 0))" },
			{ "T", "all a ((ex x:bv[4] (x > { 2 }:bv[4] && x < { 4 }:bv[4] "
				"&& (x = { 3 }:bv[4] -> a = 0))) <-> (a = 0))" },
			{ "T", "all a ((ex x:bv[4] (x > { 2 }:bv[4] && x < { 4 }:bv[4] && a = 0)) "
				"<-> (a = 0))" },
			{ "T", "all x:bv[4] (x < { 3 }:bv[4] || x >= { 3 }:bv[4])" },
			{ "F", "ex x:bv[4] (x < { 2 }:bv[4] && x > { 5 }:bv[4])" },
			{ "F", "ex x:bv[4] (x <= { 2 }:bv[4] && x != { 0 }:bv[4] && x != { 1 }:bv[4] "
				"&& x != { 2 }:bv[4])" },
			{ "T", "all x:bv[2] (x = { 0 }:bv[2] || x > { 0 }:bv[2])" },
			{ "F", "ex x:bv[2] (x > { 3 }:bv[2])" },
			{ "T", "all y:bv[4] ((ex x:bv[4] (x = { 1 }:bv[4] "
				"&& y:bv[4] + { 1 }:bv[4] = { 3 }:bv[4])) "
				"<-> (y:bv[4] = { 2 }:bv[4]))" },
			{ "T", "all a, b ((ex x:bv[4] ((x = { 1 }:bv[4] || a = 0) && b = 0)) "
				"<-> (b = 0))" },
			{ "T", "all a, b ((all x:bv[4] ((x = { 1 }:bv[4] && a = 0) || b = 0)) "
				"<-> (b = 0))" },
			{ "T", "all a, y:bv[4] ((ex x:bv[4] (x = y:bv[4] && (x = { 1 }:bv[4] "
				"-> a = 0))) <-> (y:bv[4] = { 1 }:bv[4] -> a = 0))" },
			{ "T", "all a, y:bv[4] ((all x:bv[4] (x = { 2 }:bv[4] || x != y:bv[4] "
				"|| a = 0)) <-> (y:bv[4] = { 2 }:bv[4] || a = 0))" },
			{ "T", "all a ((ex x:bv[4] (x = { 1 }:bv[4] && all x:bv[4] (x = { 1 }:bv[4] "
				"|| a = 0))) <-> (a = 0))" },
			{ "T", "all a, b (ex x:bv[4] ex y:bv[4] ((x = { 1 }:bv[4] || a = 0) && y = x "
				"&& (y = { 1 }:bv[4] || b = 0)))" },
			{ "T", "all a, b ((all x:bv[4] all y:bv[4] ((x = { 1 }:bv[4] && a = 0) "
				"|| y != x || b = 0)) <-> (b = 0))" },
			{ "T", "all a ((all i:bv[1] all j:bv[1] ex x:bv[4] "
				"ex y:bv[4] ((i = { 0 }:bv[1] -> x = { 2 }:bv[4]) "
				"&& (i != { 0 }:bv[1] -> x = { 3 }:bv[4]) && (j = { 0 }:bv[1] "
				"-> y = x) && (j != { 0 }:bv[1] -> y = { 4 }:bv[4]) "
				"&& (y = { 3 }:bv[4] -> a = 0))) <-> (a = 0))" },
			{ "T", "all a, b ((ex x:bv[4] ex y:bv[4] ((x = { 1 }:bv[4] || a = 0) && y = x "
				"&& (y != { 1 }:bv[4] || b = 0))) <-> (a = 0 || b = 0))" },
			{ "T", "all a, b ((ex x:bv[4] all y:bv[4] ((x = { 1 }:bv[4] || a = 0) "
				"&& (y = x || b = 0))) <-> (b = 0))" },
			{ "T", "all a, b ((all x:bv[4] ex y:bv[4] ((x = { 1 }:bv[4] && a = 0) "
				"|| (y = x && b = 0))) <-> (b = 0))" },
			{ "T", "all a, c, z:bv[4] ((ex x:bv[4] ex y:bv[4] ((x = { 1 }:bv[4] || a = 0) "
				"&& (x = { 3 }:bv[4] || y = z:bv[4]) && (y = { 2 }:bv[4] "
				"|| c = 0))) <-> (a = 0 || z:bv[4] = { 2 }:bv[4] || c = 0))" },
			{ "T", "all a, y:bv[4] ((ex x:bv[4] ((x | y:bv[4] = { 3 }:bv[4] "
				"|| x = { 1 }:bv[4]) && (x | y = { 3 }:bv[4] "
				"|| x = { 2 }:bv[4]) && (x | y != { 3 }:bv[4] || a = 0))) "
				"<-> (a = 0 && y:bv[4] & { 12 }:bv[4] = { 0 }:bv[4]))" },
			{ "T", "ex x:bv[4] (x = { 3 }:bv[4] && x + { 5 }:bv[4] = { 8 }:bv[4])" },
			{ "T", "all x:bv[1] (x = { 0 }:bv[1] || x = { 1 }:bv[1])" },
			{ "F", "ex x:bv[1] (x != { 0 }:bv[1] && x != { 1 }:bv[1])" },
			{ "T", "ex x:bv[4] (x = { 1 }:bv[4] || { 1 }:bv[4] = x || x = { 2 }:bv[4] "
				"|| { 2 }:bv[4] = x || x = { 3 }:bv[4])" },
			{ "T", "all a, b ((ex x:bv[4] (x = 0 && a = 0 || x = { 1 }:bv[4] && b = 0)) "
				"<-> (a = 0 || b = 0))" },
			{ "T", "all a, b ((ex x:bv[4] (x = 0 && a = 0 || x = 1 && b = 0)) <-> (a = 0 "
				"|| b = 0))" },
			{ "T", "all a, b ((ex x:bv[1] (x = 0 && a = 0 || x = 1 && b = 0)) <-> (a = 0 "
				"|| b = 0))" },
			{ "T", "all a ((all x:bv[4] (x != 1 || x = { 0 }:bv[4] || x = 0 || a = 0)) "
				"<-> (a = 0))" },
			{ "T", "all a ((all x:bv[4] (x != 0 || a = 0)) <-> (a = 0))" },
			{ "T", "all a ((all x:bv[4] (x != { 2 }:bv[4] || a = 0)) <-> (a = 0))" },
			{ "F", "all x:bv[4] all y:bv[4] ((x = { 1 }:bv[4] && y = { 2 }:bv[4]) "
				"|| (x = { 3 }:bv[4] && y = { 4 }:bv[4]))" },
		});
	}
}

namespace {

// The formulas of @p laws, each true, at the widths 8, 32 and 128: `#` stands
// for the type, MAX for its largest number.
void check_at_every_width(const std::vector<std::string>& laws) {
	const std::vector<std::vector<std::string>> widths = {
		{ "bv[8]", "255" },
		{ "bv[32]", "4294967295" },
		{ "bv[128]", "340282366920938463463374607431768211455" },
	};
	auto put = [](std::string s, const std::string& sign,
		const std::string& text)
	{
		for (size_t i = s.find(sign); i != std::string::npos;
			i = s.find(sign, i + text.size()))
				s.replace(i, sign.size(), text);
		return s;
	};
	std::vector<question> questions;
	for (const std::string& law : laws)
		for (const auto& w : widths) questions.push_back(
			{ "T", put(put(law, "MAX", w[1]), "#", w[0]) });
	check_answers(questions);
}

} // namespace

TEST_SUITE("laws at several widths") {

	TEST_CASE("four variables") {
		check_at_every_width({
			"all a:# all b:# all c:# all d:# (a + b) + (c + d) = (d + c) + (b + a)",
			"ex a:# ex b:# ex c:# ex d:# a < b && b < c && c < d "
				"&& d - a >= { 3 }:#",
			"all a:# all b:# all c:# all d:# a & (b | c) | d = (a & b) | (a & c) "
				"| d",
			"ex a:# ex b:# ex c:# ex d:# a > { 0 }:# && b = a * { 3 }:# "
				"&& c = b + a && d = c >> { 2 }:# && d > { 0 }:#",
			"all a:# all b:# all c:# all d:# (a ^ b) ^ c = a ^ (b ^ c) "
				"&& a | d = d | a",
			"ex a:# ex b:# ex c:# ex d:# a % { 5 }:# = { 2 }:# && b = a + { 3 }:# "
				"&& c = a | b && d = c & a && d !>= b",
			"all a:# all b:# all c:# all d:# a | b >= a && a | b >= b "
				"&& c & d <= c && c & d <= d",
			"ex a:# ex b:# ex c:# ex d:# a > { 0 }:# && b = a << { 1 }:# && b > a "
				"&& c = b << { 1 }:# && d = c >> { 1 }:# && d = b",
			"all a:# ex b:# all c:# ex d:# a + b = { 0 }:# && c + d = { 0 }:#",
			"all a:# ex b:# all c:# ex d:# b = a ^ { MAX }:# && d = c ^ b",
			"all a:# ex b:# all c:# ex d:# b = a + { 1 }:# && d = b ^ c",
			"all a:# ex b:# all c:# ex d:# b = a >> { 1 }:# && b <= a "
				"&& d = c << { 1 }:#",
		});
	}

	TEST_CASE("eight variables") {
		check_at_every_width({
			"all a:# all b:# all c:# all d:# all e:# all f:# all g:# "
				"all h:# a + b + c + d = d + c + b + a "
				"&& e | f | g | h = h | g | f | e",
			"ex a:# ex b:# ex c:# ex d:# ex e:# ex f:# ex g:# ex h:# a < b "
				"&& b < c && c < d && d < e && e < f && f < g && g < h "
				"&& h - a >= { 7 }:#",
			"all a:# all b:# all c:# all d:# all e:# all f:# all g:# "
				"all h:# (a & b) | (c & d) | (e & f) | (g & h) = (b & a) "
				"| (d & c) | (f & e) | (h & g)",
			"ex a:# ex b:# ex c:# ex d:# ex e:# ex f:# ex g:# ex h:# a > { 0 }:# "
				"&& b = a * { 2 }:# && b > a && c = b + a && d = c >> { 1 }:# "
				"&& e = d + a && f = e % { 7 }:# && g = f + a && h = g & a "
				"&& h > { 0 }:#",
			"all a:# all b:# all c:# all d:# all e:# all f:# all g:# "
				"all h:# a ^ b ^ c ^ d = d ^ c ^ b ^ a && e !^ f = f !^ e "
				"&& g !& h = h !& g",
			"ex a:# ex b:# ex c:# ex d:# ex e:# ex f:# ex g:# ex h:# a < b "
				"&& b < c && c < d && e = a + d && f = b + c && g = e ^ f "
				"&& h = g & { 15 }:# && h > { 0 }:#",
			"all a:# all b:# all c:# all d:# all e:# all f:# all g:# "
				"all h:# ((a & b) | (c ^ d)) + ((e | f) & (g !^ h)) = ((e "
				"| f) & (g !^ h)) + ((a & b) | (c ^ d))",
			"all a:# ex b:# all c:# ex d:# all e:# ex f:# all g:# "
				"ex h:# a + b = { 0 }:# && c + d = { 0 }:# && e + f = { 0 }:# "
				"&& g + h = { 0 }:#",
			"all a:# ex b:# all c:# ex d:# all e:# ex f:# all g:# "
				"ex h:# b = a ^ { MAX }:# && d = c + { 1 }:# "
				"&& f = e >> { 1 }:# && f <= e && h = g | { 1 }:#",
			"all a:# ex b:# all c:# ex d:# all e:# ex f:# all g:# "
				"ex h:# b = a + { 1 }:# && d = b + c && f = d ^ e && h = f & g",
		});
	}

	TEST_CASE("sixteen variables") {
		check_at_every_width({
			"all a:# all b:# all c:# all d:# all e:# all f:# all g:# all h:# "
				"all i:# all j:# all k:# all l:# all m:# all o:# all p:# "
				"all q:# a + b + c + d + e + f + g + h = h + g + f + e + d + c "
				"+ b + a && i | j | k | l | m | o | p | q = q | p | o | m | l "
				"| k | j | i",
			"ex a:# ex b:# ex c:# ex d:# ex e:# ex f:# ex g:# ex h:# ex i:# ex j:# "
				"ex k:# ex l:# ex m:# ex o:# ex p:# ex q:# a < b && b < c "
				"&& c < d && d < e && e < f && f < g && g < h && h < i "
				"&& i < j && j < k && k < l && l < m && m < o && o < p "
				"&& p < q && q - a >= { 15 }:#",
			"all a:# all b:# all c:# all d:# all e:# all f:# all g:# all h:# "
				"all i:# all j:# all k:# all l:# all m:# all o:# all p:# "
				"all q:# (a & b) | (c & d) | (e & f) | (g & h) | (i & j) "
				"| (k & l) | (m & o) | (p & q) = (b & a) | (d & c) | (f & e) "
				"| (h & g) | (j & i) | (l & k) | (o & m) | (q & p)",
			"ex a:# ex b:# ex c:# ex d:# ex e:# ex f:# ex g:# ex h:# ex i:# ex j:# "
				"ex k:# ex l:# ex m:# ex o:# ex p:# ex q:# a > { 0 }:# "
				"&& b = a * { 2 }:# && b > a && c = b + a && d = c >> { 1 }:# "
				"&& e = d + a && f = e % { 7 }:# && g = f + a && h = g & a "
				"&& h > { 0 }:# && i = a | b && j = i ^ c && k = j & d "
				"&& l = k + e && m = l >> { 1 }:# && o = m | f && p = o ^ g "
				"&& q = p & h && q > { 0 }:#",
			"all a:# all b:# all c:# all d:# all e:# all f:# all g:# all h:# "
				"all i:# all j:# all k:# all l:# all m:# all o:# all p:# "
				"all q:# a ^ b ^ c ^ d ^ e ^ f ^ g ^ h "
				"= h ^ g ^ f ^ e ^ d ^ c ^ b ^ a && i !^ j = j !^ i "
				"&& k !& l = l !& k && m !| o = o !| m && p | q >= p "
				"&& p | q >= q",
			"ex a:# ex b:# ex c:# ex d:# ex e:# ex f:# ex g:# ex h:# ex i:# ex j:# "
				"ex k:# ex l:# ex m:# ex o:# ex p:# ex q:# a < b && b < c "
				"&& c < d && d < e && e < f && f < g && g < h && i = a + h "
				"&& j = b + g && k = c + f && l = d + e && m = i ^ j "
				"&& o = k ^ l && p = m ^ o && q = p + a && q > a",
			"all a:# all b:# all c:# all d:# all e:# all f:# all g:# all h:# "
				"all i:# all j:# all k:# all l:# all m:# all o:# all p:# "
				"all q:# a | b >= a && c | d >= c && e | f >= e && g | h >= g "
				"&& i & j <= i && k & l <= k && m & o <= m && p & q <= p",
			"all a:# ex b:# all c:# ex d:# all e:# ex f:# all g:# ex h:# all i:# "
				"ex j:# all k:# ex l:# all m:# ex o:# all p:# "
				"ex q:# a + b = { 0 }:# && c + d = { 0 }:# && e + f = { 0 }:# "
				"&& g + h = { 0 }:# && i + j = { 0 }:# && k + l = { 0 }:# "
				"&& m + o = { 0 }:# && p + q = { 0 }:#",
			"all a:# ex b:# all c:# ex d:# all e:# ex f:# all g:# ex h:# all i:# "
				"ex j:# all k:# ex l:# all m:# ex o:# all p:# "
				"ex q:# b = a ^ { MAX }:# && d = c + b && f = e & b "
				"&& h = g | d && j = i ^ f && l = k + j && o = m & l "
				"&& q = p | o",
		});
	}

	TEST_CASE("one variable and a constant") {
		check_answers({
			{ "T", "all a:bv[8] a * { 0 }:bv[8] = { 0 }:bv[8]" },
			{ "T", "all a:bv[8] a * { 1 }:bv[8] = a" },
			{ "T", "ex a:bv[8] a * { 3 }:bv[8] = { 6 }:bv[8]" },
			{ "T", "all a:bv[8] a / { 1 }:bv[8] = a" },
			{ "T", "ex a:bv[8] a / { 4 }:bv[8] = { 3 }:bv[8]" },
			{ "T", "all a:bv[8] a % { 1 }:bv[8] = { 0 }:bv[8]" },
			{ "T", "ex a:bv[8] a % { 7 }:bv[8] = { 3 }:bv[8]" },
		});
	}
}
