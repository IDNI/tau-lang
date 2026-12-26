// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "boolean_algebras/qlt/qlt.h"

using namespace idni::tau_lang;

// ─── qlt_rational ─────────────────────────────────────────────────────────────

TEST_SUITE("qlt_rational — construction and properties") {

TEST_CASE("default is 0/1") {
	qlt_rational r;
	CHECK(r.p == 0);
	CHECK(r.q == 1);
	CHECK(r.is_finite());
}

TEST_CASE("integer construction") {
	qlt_rational r(7, 1);
	CHECK(r.p == 7);
	CHECK(r.q == 1);
	CHECK(r.is_finite());
}

TEST_CASE("fraction normalisation: 2/4 → 1/2") {
	qlt_rational r(2, 4);
	CHECK(r.p == 1);
	CHECK(r.q == 2);
}

TEST_CASE("fraction normalisation: -6/9 → -2/3") {
	qlt_rational r(-6, 9);
	CHECK(r.p == -2);
	CHECK(r.q == 3);
}

TEST_CASE("negative denominator flips sign: 3/-4 → -3/4") {
	qlt_rational r(3, -4);
	CHECK(r.p == -3);
	CHECK(r.q == 4);
}

TEST_CASE("zero is 0/1 after normalisation") {
	qlt_rational r(0, 5);
	CHECK(r.p == 0);
	CHECK(r.q == 1);
}

TEST_CASE("pos_inf factory") {
	auto r = qlt_rational::make_pos_inf();
	CHECK(r.is_pos_inf());
	CHECK(!r.is_neg_inf());
	CHECK(!r.is_finite());
	CHECK(!r.is_sym());
}

TEST_CASE("neg_inf factory") {
	auto r = qlt_rational::make_neg_inf();
	CHECK(r.is_neg_inf());
	CHECK(!r.is_pos_inf());
	CHECK(!r.is_finite());
}

TEST_CASE("sym factory") {
	auto r = qlt_rational::make_sym("alpha");
	CHECK(r.is_sym());
	CHECK(r.sym == "alpha");
	CHECK(!r.is_finite());
	CHECK(!r.is_pos_inf());
	CHECK(!r.is_neg_inf());
}

TEST_CASE("equality of equal fractions") {
	CHECK(qlt_rational(1, 2) == qlt_rational(2, 4));
}

TEST_CASE("inequality of different fractions") {
	CHECK(qlt_rational(1, 3) != qlt_rational(1, 4));
}

TEST_CASE("pos_inf equals pos_inf") {
	CHECK(qlt_rational::make_pos_inf() == qlt_rational::make_pos_inf());
}

TEST_CASE("neg_inf equals neg_inf") {
	CHECK(qlt_rational::make_neg_inf() == qlt_rational::make_neg_inf());
}

TEST_CASE("pos_inf != neg_inf") {
	CHECK(qlt_rational::make_pos_inf() != qlt_rational::make_neg_inf());
}

TEST_CASE("sym equality by name") {
	CHECK(qlt_rational::make_sym("a") == qlt_rational::make_sym("a"));
	CHECK(qlt_rational::make_sym("a") != qlt_rational::make_sym("b"));
}

TEST_CASE("ordering: -inf < 0") {
	CHECK(qlt_rational::make_neg_inf() < qlt_rational(0, 1));
}

TEST_CASE("ordering: 0 < +inf") {
	CHECK(qlt_rational(0, 1) < qlt_rational::make_pos_inf());
}

TEST_CASE("ordering: -inf < +inf") {
	CHECK(qlt_rational::make_neg_inf() < qlt_rational::make_pos_inf());
}

TEST_CASE("ordering: 1/3 < 1/2") {
	CHECK(qlt_rational(1, 3) < qlt_rational(1, 2));
}

TEST_CASE("ordering: -1 < 0 < 1") {
	CHECK(qlt_rational(-1, 1) < qlt_rational(0, 1));
	CHECK(qlt_rational(0, 1)  < qlt_rational(1, 1));
}

TEST_CASE("ordering: sym > +inf") {
	CHECK(qlt_rational::make_pos_inf() < qlt_rational::make_sym("x"));
}

TEST_CASE("ordering: sym lex order") {
	CHECK(qlt_rational::make_sym("a") < qlt_rational::make_sym("b"));
	CHECK(!(qlt_rational::make_sym("b") < qlt_rational::make_sym("a")));
}

TEST_CASE("ordering: reflexive <=") {
	qlt_rational r(3, 7);
	CHECK(r <= r);
	CHECK(r >= r);
}

TEST_CASE("midpoint of 0 and 1 is 1/2") {
	qlt_rational a(0, 1), b(1, 1);
	auto m = a.midpoint(b);
	CHECK(m == qlt_rational(1, 2));
}

TEST_CASE("midpoint of -1 and 1 is 0") {
	qlt_rational a(-1, 1), b(1, 1);
	auto m = a.midpoint(b);
	CHECK(m == qlt_rational(0, 1));
}

TEST_CASE("midpoint of 1/3 and 2/3 is 1/2") {
	qlt_rational a(1, 3), b(2, 3);
	auto m = a.midpoint(b);
	CHECK(m == qlt_rational(1, 2));
}

TEST_CASE("midpoint: exact where the denominator passes long long") {
	constexpr long long max = std::numeric_limits<long long>::max();
	constexpr long long min = std::numeric_limits<long long>::min();
	// (1/a + 1/b) / 2 = (a + b) / 2ab, with ab past long long
	CHECK(qlt_rational(1, 4000000009).midpoint(qlt_rational(1, 4000000007))
		== qlt_rational(4000000008, big_int(4000000009) * 4000000007));
	CHECK(qlt_rational(1, 4000000009).midpoint(qlt_rational(1, 4000000007))
		.to_string() == "4000000008/16000000064000000063");
	CHECK(qlt_rational(min, 1).midpoint(qlt_rational(max, 1))
		== qlt_rational(-1, 2));
}

TEST_CASE("simplest_between: an integer of the gap, the nearest to 0") {
	auto s = [](qlt_rational a, qlt_rational b) { return a.simplest_between(b); };
	CHECK(*s({ 0, 1 }, { 5, 1 }) == qlt_rational(1, 1));
	CHECK(*s({ -7, 2 }, { 9, 2 }) == qlt_rational(0, 1));
	CHECK(*s({ -9, 2 }, { -3, 2 }) == qlt_rational(-2, 1));
	CHECK(*s({ 4, 1 }, { 6, 1 }) == qlt_rational(5, 1));
	CHECK(*s({ -6, 1 }, { -4, 1 }) == qlt_rational(-5, 1));
}

TEST_CASE("simplest_between: the least denominator when no integer lies there") {
	auto s = [](qlt_rational a, qlt_rational b) { return a.simplest_between(b); };
	CHECK(*s({ 0, 1 }, { 1, 1 }) == qlt_rational(1, 2));
	CHECK(*s({ 1, 2 }, { 1, 1 }) == qlt_rational(2, 3));
	CHECK(*s({ 1, 3 }, { 2, 3 }) == qlt_rational(1, 2));
	CHECK(*s({ 9, 2 }, { 5, 1 }) == qlt_rational(14, 3));
	CHECK(*s({ 3, 10 }, { 1, 3 }) == qlt_rational(4, 13));
	CHECK(*s({ -2, 3 }, { -1, 2 }) == qlt_rational(-3, 5));
	CHECK(*s({ -1, 1 }, { -1, 2 }) == qlt_rational(-2, 3));
}

TEST_CASE("simplest_between: nothing between equal or reversed ends") {
	CHECK_FALSE(qlt_rational(1, 2).simplest_between(qlt_rational(1, 2)));
	CHECK_FALSE(qlt_rational(1, 1).simplest_between(qlt_rational(0, 1)));
	CHECK_FALSE(qlt_rational(0, 1).simplest_between(
		qlt_rational::make_pos_inf()));
}

TEST_CASE("simplest_between: it lies inside, and no smaller denominator does") {
	// every gap between fractions of denominator up to 12 in [-2, 2]
	std::vector<qlt_rational> pts;
	for (long long q = 1; q <= 12; ++q)
		for (long long p = -2 * q; p <= 2 * q; ++p)
			pts.emplace_back(p, q);
	for (const auto& a : pts) for (const auto& b : pts) {
		if (!(a < b)) continue;
		auto m = a.simplest_between(b);
		REQUIRE(m);
		CHECK(a < *m);
		CHECK(*m < b);
		for (long long q = 1; big_int(q) < m->q; ++q)
			for (long long p = -2 * q; p <= 2 * q; ++p) {
				const qlt_rational r(p, q);
				CHECK_FALSE((a < r && r < b));
			}
	}
}

TEST_CASE("simplest_between: a gap narrowed a thousand times stays small") {
	const qlt_rational hi(5, 1);
	qlt_rational lo(0, 1);
	for (int i = 0; i < 1000; ++i) {
		auto m = lo.simplest_between(hi);
		REQUIRE(m);
		CHECK(lo < *m);
		CHECK(*m < hi);
		lo = *m;
	}
	CHECK(lo.q <= 1000);
}

TEST_CASE("simplest_between: past long long, exactly") {
	const qlt_rational a(1, 4000000009), b(1, 4000000007);
	CHECK(*a.simplest_between(b) == qlt_rational(1, 4000000008));
	// neighbours whose mediant, the simplest fraction between them, has
	// the denominator 2^63 + 1
	const qlt_rational c(1, 4611686018427387905LL), d(1, 4611686018427387904LL);
	auto m = c.simplest_between(d);
	REQUIRE(m);
	CHECK(m->to_string() == "2/9223372036854775809");
}

TEST_CASE("simplest_between: a deep continued fraction is fast") {
	// consecutive ratios of Fibonacci numbers of about 300 digits: the
	// gap's continued fraction has some 1400 partial quotients
	big_int f0 = 0, f1 = 1;
	for (int i = 0; i < 1440; ++i) { big_int t = f0 + f1; f0 = f1; f1 = t; }
	big_int f2 = f0 + f1;
	const qlt_rational a(f0, f1), b(f1, f2);
	const qlt_rational& lo = a < b ? a : b;
	const qlt_rational& hi = a < b ? b : a;
	auto m = lo.simplest_between(hi);
	REQUIRE(m);
	CHECK(lo < *m);
	CHECK(*m < hi);
}

TEST_CASE("add: 1/3 + 1/6 = 1/2") {
	qlt_rational a(1, 3), b(1, 6);
	auto s = a.add(b);
	CHECK(s == qlt_rational(1, 2));
}

TEST_CASE("add: exact past long long") {
	constexpr long long max = std::numeric_limits<long long>::max();
	constexpr long long min = std::numeric_limits<long long>::min();
	CHECK(qlt_rational(max, 1).add(qlt_rational(1, 1)).to_string()
		== "9223372036854775808");
	CHECK(qlt_rational(min, 1).add(qlt_rational(-1, 1)).to_string()
		== "-9223372036854775809");
	CHECK(qlt_rational(max, 1).add(qlt_rational(-1, 1))
		== qlt_rational(max - 1, 1));
	CHECK(qlt_rational(1, max).add(qlt_rational(1, max))
		== qlt_rational(2, max));
	// a value past long long and back
	CHECK(qlt_rational(max, 1).add(qlt_rational(max, 1))
		.add(qlt_rational(-max, 1)) == qlt_rational(max, 1));
}

// Halving toward 2 from above, as a strategy that keeps a value strictly
// decreasing and above 2 does: past step 62 the denominator passes long long.
TEST_CASE("midpoint: a long chain of halvings stays exact and ordered") {
	const qlt_rational two(2, 1);
	qlt_rational x(3, 1);
	for (int k = 1; k <= 200; ++k) {
		const qlt_rational y = two.midpoint(x);
		CHECK(two < y);
		CHECK(y < x);
		x = y;
	}
	// 2 + 1/2^200
	CHECK(x == two.add(qlt_rational(1, big_int::pow(2, 200))));
}

TEST_CASE("to_string: integer") {
	CHECK(qlt_rational(5, 1).to_string() == "5");
}

TEST_CASE("to_string: negative integer") {
	CHECK(qlt_rational(-3, 1).to_string() == "-3");
}

TEST_CASE("to_string: fraction") {
	CHECK(qlt_rational(1, 3).to_string() == "1/3");
}

TEST_CASE("to_string: +inf") {
	CHECK(qlt_rational::make_pos_inf().to_string() == "+inf");
}

TEST_CASE("to_string: -inf") {
	CHECK(qlt_rational::make_neg_inf().to_string() == "-inf");
}

TEST_CASE("to_string: sym") {
	CHECK(qlt_rational::make_sym("c").to_string() == "c");
}

TEST_CASE("parse: integer zero") {
	qlt_rational r;
	CHECK(qlt_rational::parse("0", r));
	CHECK(r == qlt_rational(0, 1));
}

TEST_CASE("parse: positive integer") {
	qlt_rational r;
	CHECK(qlt_rational::parse("42", r));
	CHECK(r == qlt_rational(42, 1));
}

TEST_CASE("parse: negative integer") {
	qlt_rational r;
	CHECK(qlt_rational::parse("-7", r));
	CHECK(r == qlt_rational(-7, 1));
}

TEST_CASE("parse: fraction 3/5") {
	qlt_rational r;
	CHECK(qlt_rational::parse("3/5", r));
	CHECK(r == qlt_rational(3, 5));
}

TEST_CASE("parse: decimal 0.5") {
	qlt_rational r;
	CHECK(qlt_rational::parse("0.5", r));
	CHECK(r == qlt_rational(1, 2));
}

TEST_CASE("parse: decimal 1.25") {
	qlt_rational r;
	CHECK(qlt_rational::parse("1.25", r));
	CHECK(r == qlt_rational(5, 4));
}

TEST_CASE("parse: +inf") {
	qlt_rational r;
	CHECK(qlt_rational::parse("+inf", r));
	CHECK(r.is_pos_inf());
}

TEST_CASE("parse: -inf") {
	qlt_rational r;
	CHECK(qlt_rational::parse("-inf", r));
	CHECK(r.is_neg_inf());
}

TEST_CASE("parse: bare inf") {
	qlt_rational r;
	CHECK(qlt_rational::parse("inf", r));
	CHECK(r.is_pos_inf());
}

TEST_CASE("parse: identifier → sym") {
	qlt_rational r;
	CHECK(qlt_rational::parse("myconst", r));
	CHECK(r.is_sym());
	CHECK(r.sym == "myconst");
}

TEST_CASE("parse: identifier with underscore") {
	qlt_rational r;
	CHECK(qlt_rational::parse("x_1", r));
	CHECK(r.is_sym());
}

TEST_CASE("parse: whitespace stripped") {
	qlt_rational r;
	CHECK(qlt_rational::parse("  3 ", r));
	CHECK(r == qlt_rational(3, 1));
}

TEST_CASE("parse: invalid string returns false") {
	qlt_rational r;
	CHECK(!qlt_rational::parse("3.1.4", r));
}

TEST_CASE("parse: a decimal past long long is exact") {
	qlt_rational r;
	CHECK(qlt_rational::parse("9223372036854775807.5", r));
	CHECK(r.to_string() == "18446744073709551615/2");
	CHECK(qlt_rational::parse("-9223372036854775807.5", r));
	CHECK(r.to_string() == "-18446744073709551615/2");
	CHECK(qlt_rational::parse("9223372036854775808.", r));
	CHECK(r.to_string() == "9223372036854775808");
	CHECK(qlt_rational::parse("-9223372036854775808.1", r));
	CHECK(r.to_string() == "-92233720368547758081/10");
	CHECK(qlt_rational::parse("0.000000000000000000000000000001", r));
	CHECK(r.to_string() == "1/1000000000000000000000000000000");
	CHECK(qlt_rational::parse("123456789012345678901234567890/11", r));
	CHECK(r.to_string() == "123456789012345678901234567890/11");
	CHECK(qlt_rational::parse("1e30", r));
	CHECK(r.to_string() == "1000000000000000000000000000000");
	CHECK(qlt_rational::parse("-2.5e-20", r));
	CHECK(r.to_string() == "-1/40000000000000000000");
	// a fraction of two decimals
	CHECK(qlt_rational::parse("1e20/3e-5", r));
	CHECK(r.to_string() == "10000000000000000000000000/3");
}

TEST_CASE("parse: an exponent has any size") {
	qlt_rational r;
	CHECK(qlt_rational::parse("1e10001", r));
	CHECK(r.to_string() == "1" + std::string(10001, '0'));
	CHECK(qlt_rational::parse("1e-10001", r));
	CHECK(r.to_string() == "1/1" + std::string(10001, '0'));
	CHECK(qlt_rational::parse("0e99999999999999999999", r));
	CHECK(r == qlt_rational(0, 1));
	CHECK(!qlt_rational::parse("1e99999999999999999999x", r));
	// no memory holds these digits
	CHECK_THROWS_AS(qlt_rational::parse("1e99999999999999999999", r),
		std::bad_alloc);
}

TEST_CASE("parse: a decimal at the ends of long long") {
	constexpr long long max = std::numeric_limits<long long>::max();
	constexpr long long min = std::numeric_limits<long long>::min();
	qlt_rational r;
	CHECK(qlt_rational::parse("9223372036854775807.0", r));
	CHECK(r == qlt_rational(max, 1));
	CHECK(qlt_rational::parse("-9223372036854775808.", r));
	CHECK(r == qlt_rational(min, 1));
	// The unreduced numerator 2^63 does not fit; 2^62/5 does.
	CHECK(qlt_rational::parse("922337203685477580.8", r));
	CHECK(r == qlt_rational(max / 2 + 1, 5));
}

// qint reads its endpoints with the same exact reader.
TEST_CASE("parse: an exponent and a decimal side of a fraction") {
	qlt_rational r;
	CHECK(qlt_rational::parse("2e-3", r));
	CHECK(r == qlt_rational(1, 500));
	CHECK(qlt_rational::parse("+1.25E+2", r));
	CHECK(r == qlt_rational(125, 1));
	CHECK(qlt_rational::parse("0.5/3", r));
	CHECK(r == qlt_rational(1, 6));
	CHECK(qlt_rational::parse("1 / 2", r));
	CHECK(r == qlt_rational(1, 2));
}

TEST_CASE("parse: a fraction needs a positive denominator") {
	qlt_rational r;
	CHECK(!qlt_rational::parse("3/-4", r));
	CHECK(!qlt_rational::parse("3/0", r));
	CHECK(qlt_rational::parse("-3/4", r));
	CHECK(r == qlt_rational(-3, 4));
}

} // TEST_SUITE qlt_rational

TEST_SUITE("qlt — basic construction") {

TEST_CASE("a constant holds one point") {
	const qlt a{qlt_rational(2, 1)};
	REQUIRE(tau_constant_is_value(a));
	CHECK(a.value() == qlt_rational(2, 1));
}

TEST_CASE("operator< provides strict total order") {
	const qlt a{qlt_rational(1, 3)}, b{qlt_rational(1, 2)};
	const qlt c{qlt_rational::make_sym("c")}, d{qlt_rational::make_sym("d")};
	CHECK(a < b);
	CHECK_FALSE(b < a);
	CHECK_FALSE(a < a);
	CHECK(b < c);
	CHECK(c < d);
	CHECK_FALSE(c < b);
}

TEST_CASE("operator<=> yields equal for identical qlt") {
	const qlt a{qlt_rational(1, 2)}, b{qlt_rational(2, 4)};
	CHECK(a == b);
	CHECK((a <=> b) == std::strong_ordering::equal);
}

TEST_CASE("operator<=> yields less/greater for distinct qlt") {
	const qlt a{qlt_rational(1, 2)}, b{qlt_rational::make_sym("a")};
	CHECK((a <=> b) == std::strong_ordering::less);
	CHECK((b <=> a) == std::strong_ordering::greater);
}

TEST_CASE("to_string: singleton [3, 3] displays as '3'") {
	CHECK(qlt{qlt_rational(3, 1)}.to_string() == "3");
}

TEST_CASE("to_string: fraction singleton [1/2, 1/2] displays as '1/2'") {
	CHECK(qlt{qlt_rational(1, 2)}.to_string() == "1/2");
}

TEST_CASE("to_string: a name prints as itself") {
	CHECK(qlt{qlt_rational::make_sym("c")}.to_string() == "c");
}

TEST_CASE("qlt_sem_cmp: the canonical order is not the semantic order") {
	auto c = qlt_rational::make_sym("c");
	// canonical: a sym sorts after +inf; semantic: a sym is below +inf
	CHECK(qlt_rational::make_pos_inf() < c);
	CHECK(qlt_sem_cmp(c, qlt_rational::make_pos_inf())
		== std::partial_ordering::less);
	CHECK(qlt_sem_cmp(qlt_rational::make_pos_inf(), c)
		== std::partial_ordering::greater);
	CHECK(qlt_sem_cmp(c, qlt_rational::make_neg_inf())
		== std::partial_ordering::greater);
	CHECK(qlt_sem_cmp(qlt_rational::make_neg_inf(), c)
		== std::partial_ordering::less);
	CHECK(qlt_sem_cmp(c, c) == std::partial_ordering::equivalent);
	CHECK(qlt_sem_cmp(c, qlt_rational::make_sym("d"))
		== std::partial_ordering::unordered);
	CHECK(qlt_sem_cmp(c, qlt_rational(0, 1))
		== std::partial_ordering::unordered);
	CHECK(qlt_sem_cmp(qlt_rational(0, 1), c)
		== std::partial_ordering::unordered);
	// non-symbolic values keep the old, exact behaviour
	CHECK(qlt_sem_cmp(qlt_rational(0, 1), qlt_rational(1, 1))
		== std::partial_ordering::less);
	CHECK(qlt_sem_cmp(qlt_rational(1, 1), qlt_rational(1, 1))
		== std::partial_ordering::equivalent);
	CHECK(qlt_sem_cmp(qlt_rational::make_neg_inf(), qlt_rational::make_pos_inf())
		== std::partial_ordering::less);
}

}

TEST_SUITE("qlt — is_zero / is_one") {

TEST_CASE("the numbers 0 and 1 are neither Boolean end") {
	for (int n : { 0, 1 }) {
		const qlt v{qlt_rational(n, 1)};
		CHECK_FALSE(is_qlt_zero(v));
		CHECK_FALSE(is_qlt_one(v));
		CHECK_FALSE(v == false);
		CHECK_FALSE(v == true);
	}
}

TEST_CASE("normalize_qlt is identity") {
	const qlt a{qlt_rational(2, 4)};
	CHECK(normalize_qlt(a) == a);
}

}

TEST_SUITE("qlt — splitter") {

TEST_CASE("splitter of closed singleton [5,5] is non-empty") {
	const qlt a{qlt_rational(5, 1)};
	CHECK(qlt_splitter(a, splitter_type::upper) == a);
}

TEST_CASE("splitter of symbolic singleton [c,c] is non-empty and contained") {
	const qlt a{qlt_rational::make_sym("c")};
	CHECK(qlt_splitter(a, splitter_type::upper) == a);
}

TEST_CASE("splitter_one is non-empty") {
	CHECK(tau_constant_is_value(qlt_splitter_one()));
}

TEST_CASE("splitter_one is not top") {
	CHECK_FALSE(is_qlt_one(qlt_splitter_one()));
}

// A qlt value is one rational: splitter_one is the point 1/2, which the
// pool takes as a value (it was the set (0, 1)).
TEST_CASE("splitter_one is the point 1/2") {
	auto s = qlt_splitter_one();
	CHECK(tau_constant_is_value(s));
	auto p = qlt_point_of(s);
	REQUIRE(p.has_value());
	CHECK(*p == qlt_rational(1, 2));
}

}

TEST_SUITE("qlt — hash") {

TEST_CASE("equal qlt values have equal hashes") {
	auto h = std::hash<qlt>{};
	CHECK(h(qlt{qlt_rational(1, 2)}) == h(qlt{qlt_rational(2, 4)}));
}

TEST_CASE("equal qlt_rational values have equal hashes") {
	auto h = std::hash<qlt_rational>{};
	CHECK(h(qlt_rational(1, 2)) == h(qlt_rational(2, 4)));
}

TEST_CASE("pos_inf and neg_inf have different hashes") {
	auto h = std::hash<qlt_rational>{};
	CHECK(h(qlt_rational::make_pos_inf()) != h(qlt_rational::make_neg_inf()));
}

}

TEST_SUITE("qlt_point_of") {
	TEST_CASE("a closed finite point is read as its rational") {
		auto x = qlt_point_of(qlt{qlt_rational(3, 1)});
		REQUIRE(x.has_value());
		CHECK(*x == qlt_rational(3, 1));
	}
	TEST_CASE("a named point has no known rational") {
		CHECK_FALSE(qlt_point_of(qlt{qlt_rational::make_sym("c")}).has_value());
	}
}
