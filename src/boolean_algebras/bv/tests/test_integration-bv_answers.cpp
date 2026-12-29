// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Formulas over bitvectors and their right answers: every operation, every
// comparison, terms built of several of them, quantifiers of both kinds, and
// laws at the widths 8, 32 and 128.

#include <initializer_list>
#include <string>
#include <tuple>
#include <vector>

#include "test_answers.h"

namespace {

struct row {
	const char* right;
	std::initializer_list<unsigned> values;
};

// Each ? is one decimal number, in order.
void check_rows(const std::string& pattern, std::initializer_list<row> rows) {
	std::vector<question> questions;
	for (const auto& r : rows) {
		std::string text = pattern;
		for (unsigned v : r.values)
			text.replace(text.find('?'), 1, std::to_string(v));
		questions.push_back({ r.right, text });
	}
	check_answers(questions);
}

} // namespace

TEST_SUITE("answers over bitvectors") {

	TEST_CASE("operations under fex and fall") {
		check_answers({ { "F", "ex x:bv[2] ((fex y:bv[2] (y & x)) = x + { 1 }:bv[2])" } });
	}

	TEST_CASE("bvadd") {
		check_rows("ex x (x = { ? }:bv[4] && x + { ? }:bv[4] = { ? }:bv[4])", {
			{ "T", { 3, 5, 8 } }, { "F", { 3, 5, 9 } }, { "T", { 0, 0, 0 } },
			{ "T", { 15, 1, 0 } }, { "T", { 7, 9, 0 } }, { "T", { 6, 6, 12 } },
		});
		check_answers({ { "T", "all x x:bv[4] + { 0 }:bv[4] = x:bv[4]" } });
	}

	TEST_CASE("bvsub") {
		check_rows("ex x (x = { ? }:bv[4] && x - { ? }:bv[4] = { ? }:bv[4])", {
			{ "T", { 8, 5, 3 } }, { "F", { 8, 5, 4 } }, { "T", { 5, 5, 0 } },
			{ "T", { 0, 1, 15 } }, { "T", { 3, 5, 14 } },
		});
		check_answers({ { "T", "all x x:bv[4] - x:bv[4] = { 0 }:bv[4]" } });
	}

	TEST_CASE("bvmul") {
		check_rows("ex x (x = { ? }:bv[4] && x * { ? }:bv[4] = { ? }:bv[4])", {
			{ "T", { 3, 4, 12 } }, { "F", { 3, 4, 13 } }, { "T", { 7, 0, 0 } },
			{ "T", { 7, 1, 7 } }, { "T", { 3, 6, 2 } }, { "T", { 5, 3, 15 } },
		});
	}

	TEST_CASE("single bits") {
		check_rows("ex x (x = { ? }:bv[4] && x & { ? }:bv[4] = { ? }:bv[4])", {
			{ "T", { 5, 1, 1 } }, { "T", { 5, 2, 0 } }, { "T", { 5, 4, 4 } },
			{ "T", { 5, 8, 0 } }, { "T", { 6, 1, 0 } }, { "T", { 0, 15, 0 } },
			{ "T", { 15, 15, 15 } },
		});
	}

	TEST_CASE("bvshl_by_one") {
		check_rows("ex x ex y (x = { ? }:bv[4] && x << { ? }:bv[4] = y && y = { ? }:bv[4])", {
			{ "T", { 1, 1, 2 } }, { "T", { 4, 1, 8 } }, { "T", { 8, 1, 0 } },
			{ "T", { 6, 1, 12 } },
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
		check_rows("ex x ex y (x = { ? }:bv[4] && x >> { ? }:bv[4] = y && y = { ? }:bv[4])", {
			{ "T", { 4, 1, 2 } }, { "T", { 8, 1, 4 } }, { "T", { 1, 1, 0 } },
			{ "T", { 6, 1, 3 } },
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
		check_answers({ { "T", "ex x (x = { 1 }:bv[4] && x !<= { 0 }:bv[4])" } });
	}

	TEST_CASE("bvdiv") {
		check_rows("ex x ex y (x = { ? }:bv[4] && x / { ? }:bv[4] = y && y = { ? }:bv[4])", {
			{ "T", { 10, 3, 3 } }, { "F", { 10, 3, 2 } }, { "T", { 9, 3, 3 } },
			{ "T", { 0, 5, 0 } }, { "T", { 7, 4, 1 } }, { "T", { 1, 1, 1 } },
		});
		check_answers({ { "T", "all x:bv[4] x / { 0 }:bv[4] = { 15 }:bv[4]" } });
	}

	TEST_CASE("bvmod") {
		check_rows("ex x ex y (x = { ? }:bv[4] && x % { ? }:bv[4] = y && y = { ? }:bv[4])", {
			{ "T", { 10, 3, 1 } }, { "F", { 10, 3, 2 } }, { "T", { 9, 3, 0 } },
			{ "T", { 7, 4, 3 } }, { "T", { 0, 3, 0 } },
		});
		check_answers({
			{ "T", "all x x:bv[4] % { 4 }:bv[4] < { 4 }:bv[4]" },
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
		check_rows("ex x (x = { ? }:bv[4] && min(x, { ? }:bv[4]) = { ? }:bv[4])", {
			{ "T", { 3, 5, 3 } }, { "F", { 3, 5, 5 } }, { "T", { 5, 3, 3 } },
			{ "T", { 12, 3, 3 } }, { "F", { 12, 3, 12 } },
		});
		check_rows("ex x ex y (x = { ? }:bv[4] && y = { ? }:bv[4] && min(x, y) = { ? }:bv[4])", {
			{ "T", { 7, 7, 7 } }, { "T", { 9, 2, 2 } }, { "F", { 9, 2, 9 } },
		});
	}

	TEST_CASE("bvmax") {
		check_rows("ex x (x = { ? }:bv[4] && max(x, { ? }:bv[4]) = { ? }:bv[4])", {
			{ "T", { 3, 5, 5 } }, { "F", { 3, 5, 3 } }, { "T", { 5, 3, 5 } },
			{ "T", { 12, 3, 12 } }, { "F", { 12, 3, 3 } },
		});
		check_rows("ex x ex y (x = { ? }:bv[4] && y = { ? }:bv[4] && max(x, y) = { ? }:bv[4])", {
			{ "T", { 7, 7, 7 } }, { "T", { 9, 2, 9 } }, { "F", { 9, 2, 2 } },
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
		check_answers({ { "F", "ex x x:bv[4] != x:bv[4]" } });
		check_rows("ex x ex y (x = { ? }:bv[4] && y = { ? }:bv[4] && x != y)", {
			{ "F", { 0, 0 } }, { "T", { 0, 1 } }, { "F", { 5, 5 } },
			{ "T", { 5, 3 } }, { "T", { 8, 0 } }, { "T", { 15, 0 } },
			{ "F", { 7, 7 } }, { "T", { 6, 7 } },
		});
		check_answers({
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
		check_answers({ { "T", "ex x ex y (x = { 8 }:bv[4] && x >> { 2 }:bv[4] = y && y = { 2 }:bv[4])" } });
	}

	TEST_CASE("bvshl bugs") {
		check_answers({
			{ "T", "ex x ex y (x = { 3 }:bv[4] && x << { 3 }:bv[4] = y && y = { 8 }:bv[4])" },
			{ "F", "ex x ex y (x = { 1 }:bv[4] && x << { 1 }:bv[4] = y && y = { 3 }:bv[4])" },
		});
	}

	TEST_CASE("bvcast") {
		check_answers({ { "T", "(bv[4]) { 2 }:bv[2] = { 2 }:bv[4]" } });
		check_rows("ex x (x = { ? }:bv[2] && (bv[4]) x = { ? }:bv[4])", {
			{ "T", { 2, 2 } }, { "T", { 3, 3 } }, { "T", { 0, 0 } },
			{ "F", { 3, 11 } }, { "F", { 2, 3 } },
		});
		check_rows("ex x (x = { ? }:bv[4] && (bv[2]) x = { ? }:bv[2])", {
			{ "T", { 7, 3 } }, { "T", { 14, 2 } }, { "T", { 4, 0 } },
			{ "F", { 7, 0 } },
		});
		check_answers({
			{ "T", "ex x (x = { 5 }:bv[4] && (bv[4]) x = { 5 }:bv[4])" },
			{ "F", "ex x (x = { 5 }:bv[4] && (bv[4]) x = { 6 }:bv[4])" },
			{ "T", "ex x (x = { 1 }:bv[1] && (bv[64]) x = { 1 }:bv[64])" },
			{ "T", "ex x (x = { 9223372036854775808 }:bv[64] && (bv[1]) x = { 0 }:bv[1])" },
			{ "T", "ex x (x = { 3 }:bv[4] && (bv[8]) x = { 3 }:bv[8])" },
		});
	}

	TEST_CASE("bvnlt") {
		check_answers({ { "T", "ex x (x = { 3 }:bv[2] && x !< { 2 }:bv[2])" } });
		check_rows("ex x (x = { ? }:bv[4] && x !< { ? }:bv[4])", {
			{ "F", { 1, 2 } }, { "T", { 2, 2 } }, { "T", { 0, 0 } },
			{ "F", { 0, 1 } },
		});
	}

	TEST_CASE("bvngt") {
		check_answers({ { "F", "ex x (x = { 3 }:bv[2] && x !> { 2 }:bv[2])" } });
		check_rows("ex x (x = { ? }:bv[4] && x !> { ? }:bv[4])", {
			{ "T", { 1, 2 } }, { "T", { 2, 2 } }, { "T", { 0, 0 } },
			{ "T", { 0, 1 } },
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
		check_rows("ex x (x = { ? }:bv[4] && { ? }:bv[4] <= x <= { ? }:bv[4])", {
			{ "T", { 3, 2, 5 } }, { "F", { 1, 2, 5 } }, { "F", { 9, 2, 5 } },
			{ "T", { 5, 2, 5 } },
		});
		check_answers({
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
		for (const auto& [type, x, y, extra, sum] : {
			std::tuple{ "bv[4]", 2, 3, 1, 5 }, std::tuple{ "bv[8]", 20, 30, 5, 50 } })
		{
			auto n = [&](int v) { return "{ " + std::to_string(v) + " }:" + type; };
			const auto given = "ex a ex b (a = " + n(x) + " && b = " + n(y) + " && ";
			const auto plus = given + "(a + b) + " + n(extra);
			const auto total = sum + extra;
			check_answers({
				{ "T", plus + " = " + n(total) + ")" },
				{ "F", plus + " = " + n(total + 1) + ")" },
				{ "T", plus + " != " + n(total + 1) + ")" },
				{ "F", plus + " != " + n(total) + ")" },
				{ "T", given + "a + b >= " + n(sum) + ")" },
				{ "F", given + "a + b >= " + n(sum + 1) + ")" },
				{ "T", given + "a + b < " + n(sum + 1) + ")" },
				{ "F", given + "a + b < " + n(sum) + ")" },
				{ "T", given + "a + b !<= " + n(sum - 1) + ")" },
				{ "F", given + "a + b !<= " + n(sum) + ")" },
			});
		}
		check_answers({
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
		std::vector<question> questions;
		auto beside = [&](const std::string& vars, const std::string& atom) {
			questions.push_back({ "T", "all " + vars + " ((ex x (" + atom
				+ " && x:bv[4] + { 1 }:bv[4] = { 2 }:bv[4])) <-> " + atom + ")" });
		};
		for (std::string op : { "<", ">", "<=", ">=", "!<", "!>", "!<=", "!>=" })
			beside("a:qlt, b:qlt", "a " + op + " b");
		beside("a:qlt", "{ 0 }:qlt <= a <= { 1 }:qlt");
		for (std::string op : { "=", "!=" })
			beside("a:sbf, b:sbf", "a " + op + " b");
		check_answers(questions);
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
		const std::string all = "all a:# all b:# all c:# all d:# ";
		const std::string ex = "ex a:# ex b:# ex c:# ex d:# ";
		const std::string alternate = "all a:# ex b:# all c:# ex d:# ";
		check_at_every_width({
			all + "(a + b) + (c + d) = (d + c) + (b + a)",
			ex + "a < b && b < c && c < d && d - a >= { 3 }:#",
			all + "a & (b | c) | d = (a & b) | (a & c) | d",
			ex + "a > { 0 }:# && b = a * { 3 }:# && c = b + a && d = c >> { 2 }:# "
				"&& d > { 0 }:#",
			all + "(a ^ b) ^ c = a ^ (b ^ c) && a | d = d | a",
			ex + "a % { 5 }:# = { 2 }:# && b = a + { 3 }:# && c = a | b && d = c & a "
				"&& d !>= b",
			all + "a | b >= a && a | b >= b && c & d <= c && c & d <= d",
			ex + "a > { 0 }:# && b = a << { 1 }:# && b > a && c = b << { 1 }:# "
				"&& d = c >> { 1 }:# && d = b",
			alternate + "a + b = { 0 }:# && c + d = { 0 }:#",
			alternate + "b = a ^ { MAX }:# && d = c ^ b",
			alternate + "b = a + { 1 }:# && d = b ^ c",
			alternate + "b = a >> { 1 }:# && b <= a && d = c << { 1 }:#",
		});
	}

	TEST_CASE("eight variables") {
		const std::string all = "all a:# all b:# all c:# all d:# all e:# all f:# all g:# all h:# ";
		const std::string ex = "ex a:# ex b:# ex c:# ex d:# ex e:# ex f:# ex g:# ex h:# ";
		const std::string alternate = "all a:# ex b:# all c:# ex d:# all e:# ex f:# all g:# ex h:# ";
		check_at_every_width({
			all + "a + b + c + d = d + c + b + a && e | f | g | h = h | g | f | e",
			ex + "a < b && b < c && c < d && d < e && e < f && f < g && g < h "
				"&& h - a >= { 7 }:#",
			all + "(a & b) | (c & d) | (e & f) | (g & h) "
				"= (b & a) | (d & c) | (f & e) | (h & g)",
			ex + "a > { 0 }:# && b = a * { 2 }:# && b > a && c = b + a "
				"&& d = c >> { 1 }:# && e = d + a && f = e % { 7 }:# && g = f + a "
				"&& h = g & a && h > { 0 }:#",
			all + "a ^ b ^ c ^ d = d ^ c ^ b ^ a && e !^ f = f !^ e && g !& h = h !& g",
			ex + "a < b && b < c && c < d && e = a + d && f = b + c && g = e ^ f "
				"&& h = g & { 15 }:# && h > { 0 }:#",
			all + "((a & b) | (c ^ d)) + ((e | f) & (g !^ h)) "
				"= ((e | f) & (g !^ h)) + ((a & b) | (c ^ d))",
			alternate + "a + b = { 0 }:# && c + d = { 0 }:# && e + f = { 0 }:# "
				"&& g + h = { 0 }:#",
			alternate + "b = a ^ { MAX }:# && d = c + { 1 }:# && f = e >> { 1 }:# && f <= e "
				"&& h = g | { 1 }:#",
			alternate + "b = a + { 1 }:# && d = b + c && f = d ^ e && h = f & g",
		});
	}

	TEST_CASE("sixteen variables") {
		const std::string all = "all a:# all b:# all c:# all d:# all e:# all f:# all g:# all h:# all "
			"i:# all j:# all k:# all l:# all m:# all o:# all p:# all q:# ";
		const std::string ex = "ex a:# ex b:# ex c:# ex d:# ex e:# ex f:# ex g:# ex h:# ex i:# ex "
			"j:# ex k:# ex l:# ex m:# ex o:# ex p:# ex q:# ";
		const std::string alternate = "all a:# ex b:# all c:# ex d:# all e:# ex f:# all g:# ex h:# all i:# "
			"ex j:# all k:# ex l:# all m:# ex o:# all p:# ex q:# ";
		check_at_every_width({
			all + "a + b + c + d + e + f + g + h = h + g + f + e + d + c + b + a "
				"&& i | j | k | l | m | o | p | q = q | p | o | m | l | k | j | i",
			ex + "a < b && b < c && c < d && d < e && e < f && f < g && g < h "
				"&& h < i && i < j && j < k && k < l && l < m && m < o && o < p "
				"&& p < q && q - a >= { 15 }:#",
			all + "(a & b) | (c & d) | (e & f) | (g & h) | (i & j) | (k & l) | (m & o) "
				"| (p & q) = (b & a) | (d & c) | (f & e) | (h & g) | (j & i) "
				"| (l & k) | (o & m) | (q & p)",
			ex + "a > { 0 }:# && b = a * { 2 }:# && b > a && c = b + a "
				"&& d = c >> { 1 }:# && e = d + a && f = e % { 7 }:# && g = f + a "
				"&& h = g & a && h > { 0 }:# && i = a | b && j = i ^ c && k = j & d "
				"&& l = k + e && m = l >> { 1 }:# && o = m | f && p = o ^ g "
				"&& q = p & h && q > { 0 }:#",
			all + "a ^ b ^ c ^ d ^ e ^ f ^ g ^ h = h ^ g ^ f ^ e ^ d ^ c ^ b ^ a "
				"&& i !^ j = j !^ i && k !& l = l !& k && m !| o = o !| m "
				"&& p | q >= p && p | q >= q",
			ex + "a < b && b < c && c < d && d < e && e < f && f < g && g < h "
				"&& i = a + h && j = b + g && k = c + f && l = d + e && m = i ^ j "
				"&& o = k ^ l && p = m ^ o && q = p + a && q > a",
			all + "a | b >= a && c | d >= c && e | f >= e && g | h >= g && i & j <= i "
				"&& k & l <= k && m & o <= m && p & q <= p",
			alternate + "a + b = { 0 }:# && c + d = { 0 }:# && e + f = { 0 }:# "
				"&& g + h = { 0 }:# && i + j = { 0 }:# && k + l = { 0 }:# "
				"&& m + o = { 0 }:# && p + q = { 0 }:#",
			alternate + "b = a ^ { MAX }:# && d = c + b && f = e & b && h = g | d "
				"&& j = i ^ f && l = k + j && o = m & l && q = p | o",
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
